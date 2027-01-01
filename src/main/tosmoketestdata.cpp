// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: data. See tosmoketest.cpp.

#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtGui/QMouseEvent>
#include <QtGui/QKeyEvent>
#include <QtGui/QDrag>
#include <QtCore/QMimeData>
#include <QtCore/QScopeGuard>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QStyle>
#include <QtWidgets/QStyleOptionButton>
#include <QtGui/QWindow>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QAbstractItemDelegate>
#include <QtWidgets/QTabWidget>
#include <QtCore/QSettings>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QProgressBar>
#include "core/toquestion.h"
#include "core/toglobalevent.h"
#include "tools/toresultextent.h"
#include "tools/todescribe.h"
#include "tools/toextentview.h"
#include "editor/tomodeleditor.h"
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonDocument>
#include "assistant/toassistanttools.h"
#include "assistant/toassistantsession.h"
#include "assistant/toassistantgui.h"
#include "main/tosmoketestparts.h"
#include "result/toresultrecord.h"
#include "main/toapplication.h"
#include "connection/toqmysqltraits.h"
#include "connection/tooracleconfiguration.h"
#include "main/tomessage.h"
#include <QtCore/QThread>
#include <QtWidgets/QDialog>
#include <QtWidgets/QToolButton>
#include <atomic>
#include <stdexcept>

// The key that opens a cell for typing: F2, and Return on macOS
static int editKey()
{
#ifdef Q_OS_MACOS
    return Qt::Key_Return;
#else
    return Qt::Key_F2;
#endif
}

// The system's first key for a move in a line (Home is none on macOS)
static QKeyCombination lineKey(QKeySequence::StandardKey move)
{
    const QList<QKeySequence> keys = QKeySequence::keyBindings(move);
    return keys.isEmpty() ? QKeyCombination(move == QKeySequence::MoveToEndOfLine ? Qt::Key_End : Qt::Key_Home) : keys.first()[0];
}

QString toSmokeTest::otherSession(const QString &sql)
{
    // A session of the pool may have been closed by the server meanwhile (a
    // step that sets an idle timeout sets and resets it in whichever session
    // each statement gets): TOra says so and drops it, and the next one asked
    // for is another. That is not what the caller is testing.
    QString problem;
    for (int attempt = 0; attempt < 3; attempt++)
    {
        try
        {
            toConnectionSubLoan other(*m_connection);
            toQuery query(other, sql, toQueryParams());
            const QString value = query.eof() ? QString("(none)") : (QString) query.readValue();
            // what the statement changed stays: a session of the pool rolls
            // back when it is given back
            while (!query.eof())
                query.readValue();
            if (other->hasTransaction())
                other->commit();
            return value;
        }
        catch (const QString &said)
        {
            problem = said;
            if (!said.contains("closed this session"))
                break;
        }
    }
    return "error: " + problem;
}

// A statement that changes rows, committed. (Oracle: in a block with its
// commit. Read like a query, as otherSession reads it, the statement ends in
// an error there before the commit.)
QString toSmokeTest::otherChange(const QString &sql)
{
    return otherSession(m_oracle ? "begin " + sql + "; commit; end;" : sql);
}

void toSmokeTest::dataFailuresTest(toBrowser *browser)
{
    // The Data tab where something goes wrong or moves under it: a key that
    // changes, a value the database refuses and its correction, a commit
    // that fails, a row a trigger leaves out, no session to post in. Each
    // is judged by what another session finds in the table.
    m_doing = "edit failures";
    const QString table = m_pg ? "tora_key_move" : "TORA_KEY_MOVE";
    const QString pair = m_pg ? "tora_key_pair" : "TORA_KEY_PAIR";
    const QString defer = m_pg ? "tora_key_defer" : "TORA_KEY_DEFER";
    const auto runAll = [&](const QStringList &statements)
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
    const auto dropOf = [&](const QString &name)
    {
        return m_oracle ? "begin execute immediate 'drop table " + name + " purge'; exception when others then null; end;"
                        : "drop table if exists " + name;
    };
    const auto print = [&](const QString &name, const QString &key, const QString &value)
    {
        return otherSession(m_pg ? "select string_agg(" + key + " || '=' || " + value + ", ',' order by " + key + ") from " + name
                          : m_oracle ? "select listagg(" + key + " || '=' || " + value + ", ',') within group (order by " + key + ") from " + name
                          : "select group_concat(concat(" + key + ", '=', " + value + ") order by " + key + " separator ',') from " + name);
    };
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    const auto column = [&](const QString &heading)
    {
        for (int c = 0; c < grid->editModel()->columnCount(); ++c)
            if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().toUpper() == heading)
                return c;
        return -1;
    };
    const auto rowOf = [&](const QString &heading, const QString &value)
    {
        const int c = column(heading);
        for (int r = 0; c >= 0 && r < grid->editModel()->rowCount(); ++r)
            if (grid->editModel()->index(r, c).data(Qt::EditRole).toString() == value)
                return r;
        return -1;
    };
    const auto set = [&](int row, const QString &heading, const QString &text)
    {
        if (row < 0 || column(heading) < 0)
            return false;
        grid->setCurrentIndex(grid->editModel()->index(row, column(heading)));
        return grid->editModel()->setData(grid->editModel()->index(row, column(heading)), text, Qt::EditRole);
    };
    // what TOra said since the last call: status line and window of warnings
    const auto said = [&]()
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
    const auto post = [&]()
    {
        data->save();
        waitUntil([&] { return !grid->editModel()->changed(); }, 5);
        return !grid->editModel()->changed();
    };
    const auto commit = [&]()
    {
        data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 10);
        waitQuiet(15);
    };
    const auto shows = [&](const QString &name, int rows)
    {
        browser->refresh();
        waitQuiet(15);
        if (!openData(browser, name, data, grid))
            return false;
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() >= rows; }, 10);
        return grid->editModel() && grid->editModel()->rowCount() == rows;
    };
    // the two rows as they were, and the grid reading them
    const auto fresh = [&]()
    {
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        const QString problem = runAll({ "delete from " + table, "insert into " + table + " values (1, 'one')", "insert into " + table + " values (2, 'two')" });
        data->refreshWarn();
        waitQuiet(15);
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2 && rowOf("ID", "1") >= 0 && rowOf("NAME", "two") >= 0; }, 10);
        said();
        return problem.isEmpty() && print(table, "id", "name") == "1=one,2=two" && grid->editModel()->rowCount() == 2;
    };
    const auto tidy = [&]()
    {
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        said();
        if (m_pg)
            runAll({ "drop trigger if exists tora_key_skip on " + table, "drop function if exists tora_key_skip()" });
        runAll({ dropOf(table), dropOf(pair), dropOf(defer) });
    };
    // A text with CR LF, in cells and in the key. Beside it stands a row
    // whose key has the line feed alone: it is never the one that changes.
    for (const bool byIndex : { false, true })
    {
        if (byIndex && !m_oracle)
            continue;
        const QString lines = m_pg ? "tora_key_lines" : "TORA_KEY_LINES";
        const QString cr = m_mysql ? "char(13)" : "chr(13)", lf = m_mysql ? "char(10)" : "chr(10)";
        const auto joined = [&](const QStringList &parts) { return m_mysql ? "concat(" + parts.join(", ") + ")" : parts.join(" || "); };
        const auto seen = [&](const QString &col) { return "replace(replace(" + col + ", " + cr + ", '<CR>'), " + lf + ", '<LF>')"; };
        const auto rowIs = [&](const QString &id)
        {
            return otherSession("select " + joined({ seen("code"), "'/'", seen("name"), "'/'", seen(m_oracle ? "dbms_lob.substr(doc, 200, 1)" : "doc"), "'/'", "note" })
                                + " from " + lines + " where id = " + id);
        };
        const QString two = joined({ "'one'", cr, lf, "'two'" });
        runAll({ dropOf(lines) });
        const QString made = runAll({ "create table " + lines + " (code varchar(40) primary key, id integer, name " + (m_oracle ? "nvarchar2(40)" : "varchar(40)")
                                      + ", doc " + (m_oracle ? "clob" : "text") + ", note varchar(20))" + (byIndex ? " organization index overflow" : ""),
                                      "insert into " + lines + " values (" + joined({ "'a'", cr, lf, "'1'" }) + ", 1, " + two + ", " + two + ", 'n')",
                                      "insert into " + lines + " values (" + joined({ "'a'", lf, "'1'" }) + ", 2, 'beside', 'beside', 'n')" });
        QStringList wrong;
        const auto expect = [&](const QString &what, bool done, const QString &id, const QString &wanted)
        {
            const QString heard = said();
            commit();
            const QString stored = rowIs(id);
            if (!done || stored != wanted)
                wrong << QString("%1: posted %2, the table holds [%3], said: %4").arg(what).arg(done).arg(stored, heard.left(160));
        };
        if (!made.isEmpty() || !shows(lines, 2))
            wrong << "the table could not be made or shown: " + made.simplified().left(200);
        else
        {
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "1"), column("CODE")));
            grid->duplicateRecord();
            wait(300);
            const int copy = grid->currentIndex().row();
            const bool typed = grid->editModel()->setData(grid->editModel()->index(copy, column("ID")), "3", Qt::EditRole)
                               && grid->editModel()->setData(grid->editModel()->index(copy, column("CODE")), "b\r\n3", Qt::EditRole);
            expect("a duplicated row", typed && post(), "3", "b<CR><LF>3/one<CR><LF>two/one<CR><LF>two/n");
            shows(lines, 3);
            expect("another cell of the row", set(rowOf("ID", "1"), "NOTE", "m") && post(), "1", "a<CR><LF>1/one<CR><LF>two/one<CR><LF>two/m");
            expect("a cell", set(rowOf("ID", "1"), "NAME", "x\r\ny") && post(), "1", "a<CR><LF>1/x<CR><LF>y/one<CR><LF>two/m");
            // (Oracle: after the tab's own Commit a long value is written, and a row that has one deleted, only once the rows are read again)
            if (m_oracle)
                shows(lines, 3);
            expect("a long text", set(rowOf("ID", "1"), "DOC", "x\r\ny") && post(), "1", "a<CR><LF>1/x<CR><LF>y/x<CR><LF>y/m");
            expect("the key", set(rowOf("ID", "1"), "CODE", "c\r\n1") && post(), "1", "c<CR><LF>1/x<CR><LF>y/x<CR><LF>y/m");
            shows(lines, 3);
            expect("a cell under the new key", set(rowOf("ID", "1"), "NOTE", "o") && post(), "1", "c<CR><LF>1/x<CR><LF>y/x<CR><LF>y/o");
            if (m_oracle)
                shows(lines, 3);
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "3"), column("CODE")));
            grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect);
            grid->deleteRecord();
            wait(300);
            expect("the copy deleted", post(), "3", "(none)");
            const QString left = otherSession("select count(*) from " + lines);
            if (left != "2" || rowIs("2") != "a<LF>1/beside/beside/n")
                wrong << QString("rows left: %1, the row beside: [%2]").arg(left, rowIs("2"));
        }
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        said();
        runAll({ dropOf(lines) });
        step(byIndex ? "Data tab: carriage returns in cells and in the key are kept, in a table kept in its index"
                     : "Data tab: carriage returns in cells and in the key are kept", wrong.isEmpty(),
             wrong.isEmpty() ? "added, changed, found by its key and deleted; the row beside is as it was" : wrong.join(" | "));
    }
    runAll({ dropOf(table), dropOf(pair), dropOf(defer) });
    QString problem = runAll({ "create table " + table + " (id integer primary key, name varchar(20))",
                               "insert into " + table + " values (1, 'one')", "insert into " + table + " values (2, 'two')" });
    if (!problem.isEmpty() || !shows(table, 2))
    {
        step("Data tab: the table of the failure steps", false, "it could not be made or shown: " + problem.simplified().left(200));
        tidy();
        return;
    }

    // 1. two rows exchange places in the key, in two Posts; then the row
    // that shows 7 is changed. It is the row that was 1.
    {
        const bool a = set(rowOf("ID", "1"), "ID", "7") && post();
        const bool b = set(rowOf("ID", "2"), "ID", "1") && post();
        const bool c = set(rowOf("ID", "7"), "NAME", "modified") && post();
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: a row whose key was changed and posted is the row its next change reaches", a && b && c && stored == "1=two,7=modified",
             QString("posts: %1 %2 %3; the table holds [%4]; said: %5").arg(a).arg(b).arg(c).arg(stored, heard.left(160)));
    }
    // A row that was only added is deleted before the cursor has left it:
    // nothing goes to the database, whatever else waits. The button's
    // function is called with the cursor and the selection in the row, and
    // the Post that the toolbar queues runs after it.
    {
        const auto draftGone = [&](bool duplicate, bool postedBefore)
        {
            QString report;
            if (!fresh())
                return QString("the rows were not put back");
            bool before = true;
            if (postedBefore)
                before = set(rowOf("ID", "2"), "NAME", "edited") && post();
            const int source = rowOf("ID", "1");
            grid->setCurrentIndex(grid->editModel()->index(source, column("ID")));
            if (duplicate)
                grid->duplicateRecord();
            else
                grid->addRecord();
            wait(300);
            const int draft = grid->currentIndex().row();
            const bool typed = draft == source + 1
                               && grid->editModel()->setData(grid->editModel()->index(draft, column("ID")), "7", Qt::EditRole)
                               && grid->editModel()->setData(grid->editModel()->index(draft, column("NAME")), "draft", Qt::EditRole);
            grid->selectionModel()->select(grid->editModel()->index(draft, column("ID")), QItemSelectionModel::ClearAndSelect);
            grid->deleteRecord();
            wait(600);
            const bool waits = grid->editModel()->changed();
            const bool session = data->hasUncommitted();
            data->save();
            wait(600);
            const QString heard = said();
            commit();
            const QString stored = print(table, "id", "name");
            const QString wanted = postedBefore ? "1=one,2=edited" : "1=one,2=two";
            if (!before || !typed || waits || session != postedBefore || stored != wanted || grid->editModel()->rowCount() != 2)
                report = QString("%1%2: typed %3, something waited after the delete: %4, a transaction open after it: %5, "
                                 "the table holds [%6], rows in the grid %7, said: %8")
                         .arg(duplicate ? "a duplicate" : "a new row", postedBefore ? " with a posted edit before" : "").arg(typed).arg(waits)
                         .arg(session).arg(stored).arg(grid->editModel()->rowCount()).arg(heard.left(100));
            return report;
        };
        QStringList wrong;
        for (const bool duplicate : { true, false })
            for (const bool postedBefore : { false, true })
            {
                const QString report = draftGone(duplicate, postedBefore);
                if (!report.isEmpty())
                    wrong << report;
            }
        step("Data tab: a row that was only added, a duplicate or a new one, is deleted and nothing of it reaches the table", wrong.isEmpty(),
             wrong.isEmpty() ? "four cases: the table was as before each time" : wrong.join(" | "));
    }
    // An added row and rows of the table are selected together and deleted:
    // the rows that go are the ones selected.
    if (fresh() && runAll({ "insert into " + table + " values (3, 'three')", "insert into " + table + " values (4, 'four')" }).isEmpty())
    {
        data->refreshWarn();
        waitQuiet(15);
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 4 && rowOf("ID", "4") >= 0; }, 10);
        grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "1"), column("ID")));
        grid->addRecord();
        wait(300);
        const int draft = grid->currentIndex().row();
        grid->editModel()->setData(grid->editModel()->index(draft, column("ID")), "9", Qt::EditRole);
        const int two = rowOf("ID", "2"), four = rowOf("ID", "4");
        grid->selectionModel()->select(grid->editModel()->index(draft, column("ID")), QItemSelectionModel::ClearAndSelect);
        grid->selectionModel()->select(grid->editModel()->index(two, column("ID")), QItemSelectionModel::Select);
        grid->selectionModel()->select(grid->editModel()->index(four, column("ID")), QItemSelectionModel::Select);
        grid->deleteRecord();
        wait(400);
        const bool posted = post();
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: an added row and two rows of the table, selected and deleted together: those two rows go and no other",
             // (where the rows stand is the database's choice: a table has no order)
             draft >= 0 && two >= 0 && four >= 0 && two != draft && four != draft && two != four && posted && stored == "1=one,3=three",
             QString("the new row at %1, the rows of 2 and 4 at %2 and %3; posted %4; the table holds [%5]; said: %6")
             .arg(draft).arg(two).arg(four).arg(posted).arg(stored, heard.left(120)));
    }
    // 2. the same, and the row that shows 7 is deleted
    if (fresh())
    {
        const bool a = set(rowOf("ID", "1"), "ID", "7") && post();
        const bool b = set(rowOf("ID", "2"), "ID", "1") && post();
        const int row = rowOf("ID", "7");
        bool c = row >= 0;
        if (c)
        {
            grid->setCurrentIndex(grid->editModel()->index(row, column("NAME")));
            grid->selectRow(row);
            grid->deleteRecord();
            c = post();
        }
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: a row whose key was changed and posted is the row its delete removes", a && b && c && stored == "1=two",
             QString("posts: %1 %2 %3; the table holds [%4]; said: %5").arg(a).arg(b).arg(c).arg(stored, heard.left(160)));
    }
    else
        step("Data tab: a row whose key was changed and posted is the row its delete removes", false, "the rows could not be put back");
    // 3. key and name of one row in one Post
    if (fresh())
    {
        const bool a = set(rowOf("ID", "1"), "ID", "7") && set(rowOf("ID", "7"), "NAME", "both");
        const bool b = post();
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: the key of a row and another cell of it, changed in one Post", a && b && stored == "2=two,7=both",
             QString("typed: %1; posted: %2; the table holds [%3]; said: %4").arg(a).arg(b).arg(stored, heard.left(160)));
    }
    else
        step("Data tab: the key of a row and another cell of it, changed in one Post", false, "the rows could not be put back");
    // 4. a value the database refuses, corrected in its cell, while an
    // earlier Post waits
    if (fresh())
    {
        const bool a = set(rowOf("ID", "2"), "NAME", "prior") && post();
        set(rowOf("ID", "1"), "NAME", QString(200, QChar('x')));
        const bool refused = !post();
        const QString first = said();
        const bool b = set(rowOf("ID", "1"), "NAME", "fixed") && post();
        const QString second = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: a refused value corrected in its cell is posted as corrected, and the Post before it stays",
             a && refused && b && stored == "1=fixed,2=prior",
             QString("prior post: %1; refused: %2 [%3]; corrected post: %4 [%5]; the table holds [%6]").arg(a).arg(refused).arg(first.left(100)).arg(b).arg(second.left(100), stored));
    }
    else
        step("Data tab: a refused value corrected in its cell is posted as corrected, and the Post before it stays", false, "the rows could not be put back");
    // 4a. the refused row is left by a click on another row, by a key or by
    // a row's number: cursor and mark are back in it, and the hand that moves
    // before it lets go asks nothing
    {
        const QString stepName = "Data tab: a click, a key or a row's number that leaves a row whose Post the database refuses leaves cursor and mark "
                                 "in the row that was edited, and the rest of a click does nothing";
        if (fresh())
        {
            const auto marks = [&]()
            {
                QSet<int> rows;
                for (const QModelIndex &each : grid->selectionModel()->selectedIndexes())
                    rows << each.row();
                QStringList shown;
                for (const int row : rows)
                    shown << QString::number(row);
                shown.sort();
                return shown.join(',');
            };
            const auto mouse = [&](QEvent::Type type, const QPoint &at, Qt::MouseButton button, Qt::MouseButtons held)
            {
                QMouseEvent event(type, at, grid->viewport()->mapToGlobal(at), button, held, Qt::NoModifier);
                QApplication::sendEvent(grid->viewport(), &event);
            };
            // Cancel, as the user presses it: the rows are shown as the table holds them again
            const auto putBack = [&]()
            {
                data->cancelEdit();
                waitQuiet(15);
                waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2 && rowOf("NAME", "one") >= 0 && rowOf("NAME", "two") >= 0; }, 10);
                said();
            };
            const bool typed = set(rowOf("ID", "1"), "NAME", QString(200, QChar('x')));
            said();
            const int other = rowOf("ID", "2");
            const QPoint at = grid->visualRect(grid->editModel()->index(other, column("NAME"))).center();
            mouse(QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
            const QString first = said();
            const QString pressed = QString("cursor in row %1, marked [%2]").arg(grid->currentIndex().row()).arg(marks());
            const bool backAtOnce = grid->currentIndex().row() == rowOf("ID", "1") && marks() == QString::number(rowOf("ID", "1"));
            mouse(QEvent::MouseMove, at + QPoint(2, 1), Qt::NoButton, Qt::LeftButton);
            const QString again = said();
            mouse(QEvent::MouseButtonRelease, at + QPoint(2, 1), Qt::LeftButton, Qt::NoButton);
            wait(300);
            const int edited = rowOf("ID", "1");
            const QString after = QString("cursor in row %1, marked [%2], edited row %3, Duplicate has its row: %4")
                                  .arg(grid->currentIndex().row()).arg(marks()).arg(edited).arg(grid->rowToCopy());
            const bool back = edited >= 0 && grid->currentIndex().row() == edited && marks() == QString::number(edited) && grid->rowToCopy();
            const bool still = grid->editModel()->changed();
            // with nothing to post, the next click is an ordinary one
            putBack();
            const int next = rowOf("ID", "2");
            const QPoint there = grid->visualRect(grid->editModel()->index(next, column("NAME"))).center();
            mouse(QEvent::MouseButtonPress, there, Qt::LeftButton, Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease, there, Qt::LeftButton, Qt::NoButton);
            wait(300);
            const bool ordinary = next >= 0 && grid->currentIndex().row() == next && marks() == QString::number(next);
            // the same row left by a key, and by a click on the other row's number
            QStringList otherWays;
            bool otherBack = true;
            for (const QString &way : { QString("Down"), QString("Up"), QString("the row's number") })
            {
                putBack();
                const int from = rowOf("ID", way == "Up" ? "2" : "1"), to = rowOf("ID", way == "Up" ? "1" : "2");
                const bool typedSo = set(from, "NAME", QString(200, QChar('x')));
                said();
                QString heardSo;
                bool aimed = true;
                if (way == "the row's number")
                {
                    // the numbers are the grid's own header
                    QHeaderView *numbers = grid->verticalHeader();
                    const QPoint number(numbers->viewport()->width() / 2, numbers->sectionViewportPosition(to) + numbers->sectionSize(to) / 2);
                    aimed = numbers->isVisible() && numbers->logicalIndexAt(number) == to;
                    const auto pressed = [&](QEvent::Type type, Qt::MouseButtons held)
                    {
                        QMouseEvent event(type, number, numbers->viewport()->mapToGlobal(number), Qt::LeftButton, held, Qt::NoModifier);
                        QApplication::sendEvent(numbers->viewport(), &event);
                    };
                    pressed(QEvent::MouseButtonPress, Qt::LeftButton);
                    heardSo = said();
                    pressed(QEvent::MouseButtonRelease, Qt::NoButton);
                }
                else
                {
                    QKeyEvent press(QEvent::KeyPress, way == "Up" ? Qt::Key_Up : Qt::Key_Down, Qt::NoModifier);
                    QApplication::sendEvent(grid, &press);
                }
                heardSo += said();
                wait(300);
                const bool refusedSo = !(heardSo + said()).isEmpty();
                const bool here = typedSo && aimed && refusedSo && grid->currentIndex().row() == from && marks() == QString::number(from) && grid->rowToCopy()
                                  && grid->editModel()->changed();
                otherBack = otherBack && here;
                otherWays << QString("%1: cursor in row %2, marked [%3], edited row %4, refused: %5%6").arg(way).arg(grid->currentIndex().row())
                             .arg(marks()).arg(from).arg(refusedSo).arg(aimed ? QString() : QString(", the press missed the number"));
            }
            putBack();
            const QString stored = print(table, "id", "name");
            step(stepName, typed && !first.isEmpty() && backAtOnce && again.isEmpty() && back && still && ordinary && otherBack && stored == "1=one,2=two",
                 QString("%4; after the press: %1; after the release: %2; said on the move: [%3]; row still in edit: %5; the next click is ordinary: %6; "
                         "said on the press: [%7]; the table holds [%8]")
                 .arg(pressed, after, again.left(40), otherWays.join("; ")).arg(still).arg(ordinary).arg(first.left(40), stored));
        }
        else
            step(stepName, false, "the rows could not be put back");
    }
    // 5. no session can be opened for the Post: the edit stays, the tab does
    // not close over it, and with a session it is posted
    if (fresh())
    {
        const bool typed = set(rowOf("ID", "1"), "NAME", "kept");
        QList<QSharedPointer<toConnectionSubLoan>> taken;
        const int open = toConnectionSub::open();
        try
        {
            while (toConnectionSub::open() == open && taken.size() < 12)
                taken << QSharedPointer<toConnectionSubLoan>(new toConnectionSubLoan(*m_connection));
        }
        catch (const QString &)
        {
        }
        qputenv("TORA_TEST_LOGIN_FAILS", "1");
        int closes = 0, thrown = 0;
        for (int i = 0; i < 2; ++i)
            try
            {
                if (data->mayClose())
                    ++closes;
            }
            catch (...)
            {
                ++thrown;
            }
        qunsetenv("TORA_TEST_LOGIN_FAILS");
        wait(400);      // the message is shown from the event loop
        const QString heard = said();
        const bool still = grid->editModel()->changed();
        taken.clear();
        wait(300);
        const bool posted = post();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: with no session to post in, the edit stays and the tab stays open; with one, it is posted",
             typed && closes == 0 && thrown == 0 && still && heard.contains("login fail") && posted && stored == "1=kept,2=two",
             QString("asked to close twice: closed %1, threw %2; edit still there: %3; said: %4; posted after: %5; the table holds [%6]")
             .arg(closes).arg(thrown).arg(still).arg(heard.left(120)).arg(posted).arg(stored));
    }
    else
        step("Data tab: with no session to post in, the edit stays and the tab stays open; with one, it is posted", false, "the rows could not be put back");
    // 6. the commit's answer is an error made by the test
    if (fresh())
    {
        const bool a = set(rowOf("ID", "1"), "NAME", "lost") && post();
        qputenv("TORA_TEST_DATA_COMMIT_FAILS", "1");
        data->commitPosted();
        qunsetenv("TORA_TEST_DATA_COMMIT_FAILS");
        waitUntil([&] { return rowOf("NAME", "one") >= 0; }, 10);
        const QString first = said();
        const bool waits = data->hasPending();
        const bool reread = rowOf("NAME", "one") >= 0 && rowOf("NAME", "lost") < 0;
        data->commitPosted();
        wait(500);
        const QString second = said();
        const QString stored = print(table, "id", "name");
        step("Data tab: a commit that fails says so once and for good: nothing waits, the grid shows the table, a second Commit claims nothing",
             a && !waits && reread && first.contains("failed") && !second.contains("Committed") && stored == "1=one,2=two",
             QString("posted: %1; still waiting: %2; grid read again: %3; said: [%4]; second Commit said: [%5]; the table holds [%6]")
             .arg(a).arg(waits).arg(reread).arg(first.left(140), second.left(80), stored));
    }
    else
        step("Data tab: a commit that fails says so once and for good: nothing waits, the grid shows the table, a second Commit claims nothing", false, "the rows could not be put back");
    // 6a. a row changed and not posted: the assistant is told that it waits in the grid, not in the database
    if (fresh())
    {
        const bool changed = set(rowOf("ID", "1"), "NAME", "edited");
        const bool waits = data->hasPending() && !data->hasUncommitted();
        QJsonObject context;
        bool answered = false;
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        if (const toAssistantTool *tool = toAssistantTools::find("get_context"))
            tool->run(QJsonObject(), *session, [&](const QJsonObject &given) { context = given; answered = true; });
        waitUntil([&] { return answered; }, 20);
        delete session.data();
        const QJsonObject edited = context.value("edited_in_a_grid_not_posted").toObject();
        grid->revertChanges();
        wait(300);
        step("Data tab: a row changed and not posted is told to the assistant as waiting in the grid, not as uncommitted",
             changed && waits && !edited.value("in").toArray().isEmpty() && !context.value("user_has_uncommitted_changes").toBool(),
             QString("changed: %1; waits unposted: %2; answer: %3").arg(changed).arg(waits)
             .arg(QString::fromUtf8(QJsonDocument(context).toJson(QJsonDocument::Compact)).left(260)));
    }
    // 6b. the assistant types into a row and posts it, as the user would; the commit is not its to make
    if (fresh())
    {
        toWorkSpaceSingle::Instance().setCurrentTool(m_browser);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto call = [&](const QJsonObject &input)
        {
            QJsonObject given;
            bool answered = false;
            // the grid reads the table again after a refused post
            waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() > 0; }, 10);
            if (const toAssistantTool *tool = toAssistantTools::find("edit_grid_row"))
                tool->run(input, *session, [&](const QJsonObject &answer) { given = answer; answered = true; });
            waitUntil([&] { return answered; }, 20);
            return given;
        };
        // after a refused post the grid reads the table again: the rows are looked up when it has them
        const auto ready = [&] { waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && rowOf("ID", "2") >= 0; }, 10); };
        // Cancel edit, as the button does it: the rows are read again
        const auto cancel = [&] { data->cancelEdit(); waitQuiet(15); ready(); };
        // the key's column is named as the database writes it (id on PostgreSQL)
        const auto keyId = [](const QJsonObject &answer)
        {
            const QJsonObject key = answer.value("key_of_the_row").toObject();
            return key.value(key.contains("ID") ? "ID" : "id").toString();
        };
        const QJsonObject changed = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "name", "by the tool" } } } });
        const bool waits = data->hasUncommitted();
        const QString outside = print(table, "id", "name");
        // a key that is taken: the database refuses, and nothing is left waiting in the grid
        ready();
        const QJsonObject refused = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "ID", "1" } } } });
        const bool clean = !grid->editModel()->changed();
        // the row by its key, wherever it stands; a number that names another row is refused
        ready();
        const QJsonObject byKey = call(QJsonObject { { "key", QJsonObject { { "ID", "1" } } }, { "values", QJsonObject { { "NAME", "by its key" } } },
                                                     { "post", false } });
        const bool onOne = grid->editModel()->data(grid->editModel()->index(rowOf("ID", "1"), column("NAME")), Qt::EditRole).toString() == "by its key";
        data->cancelEdit();
        ready();
        const QJsonObject crossed = call(QJsonObject { { "row", rowOf("ID", "2") + 1 }, { "key", QJsonObject { { "ID", "1" } } },
                                                       { "values", QJsonObject { { "NAME", "x" } } } });
        const QJsonObject unknown = call(QJsonObject { { "row", 1 }, { "values", QJsonObject { { "NO_SUCH", "x" } } } });
        const QJsonObject beyond = call(QJsonObject { { "row", 999 }, { "values", QJsonObject { { "NAME", "x" } } } });
        // A number alone is a place, not a row: where the grid tells its rows
        // apart by a key it is refused, the answer shows the row that stands
        // there now, and nothing is typed or posted.
        ready();
        // Nor is a row named by other columns than its key, where the grid shows the key: another row may hold those values by now.
        // (Oracle's key is the row's address, which the grid does not show: there the row is told apart by what it holds.)
        if (!m_oracle)
        {
            const QString holds = grid->editModel()->data(grid->editModel()->index(rowOf("ID", "2"), column("NAME")), Qt::EditRole).toString();
            // (what the steps before have posted and not committed stays as it is)
            const QString before = print(table, "id", "name");
            const bool edited = grid->editModel()->changed(), waiting = data->hasUncommitted();
            const QJsonObject byName = call(QJsonObject { { "key", QJsonObject { { "NAME", holds } } }, { "values", QJsonObject { { "NAME", "by its name" } } } });
            const bool untouched = grid->editModel()->changed() == edited && data->hasUncommitted() == waiting && print(table, "id", "name") == before
                                   && grid->editModel()->data(grid->editModel()->index(rowOf("ID", "2"), column("NAME")), Qt::EditRole).toString() == holds;
            if (!untouched)
            {
                if (data->hasUncommitted())
                    data->rollbackPosted();
                if (grid->editModel()->changed())
                    data->cancelEdit();
                waitQuiet(15);
                ready();
            }
            step("Assistant, edit_grid_row: a row named by a column that is not of the table's key is refused where the grid shows the key, "
                 "and nothing is changed",
                 byName.value("error").toString().contains("columns of the table's key") && !byName.contains("posted") && untouched,
                 QString("named by NAME = [%1]: %2; grid and table untouched: %3").arg(holds, QString::fromUtf8(QJsonDocument(byName).toJson(QJsonDocument::Compact)).left(220)).arg(untouched));
        }
        const QJsonObject numbered = call(QJsonObject { { "row", rowOf("ID", "2") + 1 }, { "values", QJsonObject { { "NAME", "by number" } } } });
        {
            const QJsonObject there = numbered.value("row_at_that_number_now").toObject();
            step("Assistant, edit_grid_row: a row's number alone is refused where the grid tells its rows apart by a key; the answer shows the "
                 "row that stands at the number, and nothing is changed",
                 numbered.value("error").toString().contains("with key") && !numbered.contains("posted")
                 && there.value(there.contains("ID") ? "ID" : "id").toString() == "2"
                 && !grid->editModel()->changed() && rowOf("NAME", "by number") < 0 && !print(table, "id", "name").contains("by number"),
                 QString::fromUtf8(QJsonDocument(numbered).toJson(QJsonDocument::Compact)).left(400));
        }
        // the posted row is the connection's to commit or roll back, whichever of its tabs is in front
        bool elsewhere = true;
        QString hint;
        if (m_sheet)
        {
            toWorkSpaceSingle::Instance().setCurrentTool(m_sheet);
            wait(500);
            elsewhere = toFileMenuSingle::Instance().rollbackAct->isEnabled() && toFileMenuSingle::Instance().commitAct->isEnabled();
            hint = toFileMenuSingle::Instance().rollbackAct->toolTip().simplified();
            toWorkSpaceSingle::Instance().setCurrentTool(m_browser);
            wait(500);
        }
        // Rollback goes to the tab in front and says which other tab of the connection still holds work:
        // with the SQL Editor in front holding a change of its own, and with the Schema Browser in front
        QString toldLeft, toldFromSheet = "not tried";
        if (toWorksheet *sheet = m_sheet)
        {
            const auto told = [&]
            {
                for (int waited = 0; waited < 5000; waited += 200)
                {
                    wait(200);
                    const QString now = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                    if (now.contains("Still uncommitted in"))
                        return now;
                }
                return m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
            };
            toWorkSpaceSingle::Instance().setCurrentTool(sheet);
            sheet->editor()->setText(QString("insert into %1 (id, name) values (99, 'sheet')").arg(table));
            sheet->editor()->setCursorPosition(0, 3);
            QCoreApplication::processEvents();
            if (trigger(sheet, "Execute current statement"))
            {
                for (int waited = 0; waited < 10000 && !sheet->hasTransaction(); waited += 200)
                    wait(200);
                toFileMenuSingle::Instance().rollbackAct->trigger();
                toldFromSheet = told();
                // and it stays to be read
                wait(2500);
                if (!(m_window && m_window->statusBar() && m_window->statusBar()->currentMessage().contains("Still uncommitted in")))
                    toldFromSheet = QString("replaced within 2.5 s by \"%1\"").arg(m_window->statusBar()->currentMessage().left(100));
                // whatever was told: the worksheet's change does not stay for the steps behind
                for (int waited = 0; waited < 5000 && sheet->hasTransaction(); waited += 200)
                    wait(200);
                if (sheet->hasTransaction())
                    sheet->rollbackChanges();
            }
            toWorkSpaceSingle::Instance().setCurrentTool(m_browser);
            wait(500);
            toGlobalEventSingle::Instance().setNeedCommit(sheet, true);
            toFileMenuSingle::Instance().rollbackAct->trigger();
            toldLeft = told();
            toGlobalEventSingle::Instance().setNeedCommit(sheet, false);
        }
        else
            data->rollbackPosted();
        wait(600);
        const QString after = print(table, "id", "name");
        // the columns are as wide after a change of appearance as before it
        const auto widthsOf = [&]
        {
            QStringList all;
            // not the last: it takes what room is left
            for (int i = 0; i + 1 < grid->horizontalHeader()->count(); ++i)
                all << QString::number(grid->horizontalHeader()->sectionSize(i));
            return all.join(",");
        };
        wait(1500);
        const QString widthsBefore = widthsOf();
        const toLook::Appearance appearanceWas = toLook::appearance();
        for (toLook::Appearance to : { appearanceWas == toLook::Appearance::Dark ? toLook::Appearance::Light : toLook::Appearance::Dark, appearanceWas })
        {
            toLook::setAppearance(to);
            toLook::apply();
            if (toMainWindow *main = toMainWindow::lookup())
                main->lookChanged();
            wait(1500);
        }
        const QString widthsAfter = widthsOf();
        step("Data tab: its columns are as wide after the appearance was changed and changed back", widthsBefore == widthsAfter,
             QString("before %1, after %2").arg(widthsBefore, widthsAfter));
        // null goes to the database as NULL, not as an empty text: committed, to be seen from outside
        ready();
        const QJsonObject nulled = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", QJsonValue() } } } });
        commit();
        const QString heldNull = print(table, "id", "coalesce(name, '<null>')");
        // a change of the user's that waits: the tool neither posts it nor drops it
        ready();
        const bool userTyped = set(rowOf("ID", "1"), "NAME", "the user's");
        const QJsonObject beside = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "tool" } } } });
        const QJsonObject besideTyped = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "tool" } } },
                                                           { "post", false } });
        const QJsonObject besideRefused = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "ID", "1" } } } });
        const bool userKept = grid->editModel()->changes().size() == 1 && rowOf("NAME", "the user's") >= 0 && !data->hasUncommitted();
        const QString userOutside = print(table, "id", "coalesce(name, '<null>')");
        cancel();
        // a cell holding an empty text, entered and left untouched, stays an empty text; one the user empties is NULL
        QString untouched = "not tried";
        if (!m_oracle)     // (Oracle has no empty text)
        {
            ready();
            call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "" } } } });
            commit();
            ready();
            const QModelIndex cell = grid->editModel()->index(rowOf("ID", "2"), column("NAME"));
            QStyleOptionViewItem option;
            QAbstractItemDelegate *delegate = grid->itemDelegateForIndex(cell);
            QWidget *editor = delegate->createEditor(grid->viewport(), option, cell);
            delegate->setEditorData(editor, cell);
            delegate->setModelData(editor, grid->editModel(), cell);
            delete editor;
            untouched = QString("changes waiting: %1; the cell is NULL: %2; the table holds [%3]")
                        .arg(grid->editModel()->changes().size()).arg(!cell.data(Qt::UserRole).isValid() || cell.data(Qt::UserRole).isNull())
                        .arg(print(table, "id", "coalesce(name, '<null>')"));
            cancel();
        }
        ready();
        bool emptied = false;
        {
            const QModelIndex cell = grid->editModel()->index(rowOf("ID", "1"), column("NAME"));
            QStyleOptionViewItem option;
            QAbstractItemDelegate *delegate = grid->itemDelegateForIndex(cell);
            QWidget *editor = delegate->createEditor(grid->viewport(), option, cell);
            delegate->setEditorData(editor, cell);
            if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
            {
                // as the user does it: the keys, which mark the text as changed
                line->selectAll();
                QKeyEvent press(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier);
                QApplication::sendEvent(line, &press);
            }
            delegate->setModelData(editor, grid->editModel(), cell);
            delete editor;
            emptied = grid->editModel()->changes().size() == 1 && (!cell.data(Qt::UserRole).isValid() || cell.data(Qt::UserRole).isNull());
            cancel();
        }
        // Read Only: a double click on a value of several lines shows it and lets nothing be typed
        QString looked = "the editor did not open";
        int editorsLeft = -1;
        {
            ready();
            call(QJsonObject { { "key", QJsonObject { { "ID", "1" } } }, { "values", QJsonObject { { "NAME", "two\nlines" } } } });
            commit();
            ready();
            QCheckBox *readOnly = nullptr;
            for (QCheckBox *box : data->findChildren<QCheckBox*>())
                if (box->text().remove('&') == "Read Only")
                    readOnly = box;
            const bool was = readOnly && readOnly->isChecked();
            // Large editors that were open for editing and are closed, as earlier steps leave
            // them: none of these is the one the double click opens
            for (int left = 0; left < 4; ++left)
                (new toModelEditor(grid, grid->editModel(), grid->editModel()->index(rowOf("ID", "1"), column("NAME")), false, false))->hide();
            if (readOnly)
                readOnly->setChecked(true);
            const QModelIndex cell = grid->editModel()->index(rowOf("ID", "1"), column("NAME"));
            grid->scrollTo(cell);
            m_answersOwn = true;
            QTimer::singleShot(600, this, [&looked]
            {
                // the editor that is open: those of earlier steps are closed, and may still be there
                int closed = 0;
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toModelEditor *memo = qobject_cast<toModelEditor*>(top))
                    {
                        if (!memo->isVisible())
                        {
                            ++closed;
                            continue;
                        }
                        looked = QString("title [%1]; read-only hint: %2").arg(memo->windowTitle()).arg(memo->findChild<QWidget*>("memoReadOnlyHint") != nullptr);
                        memo->reject();
                    }
                looked += QString("; closed editors still there: %1").arg(closed);
            });
            const QPoint at = grid->visualRect(cell).center();
            // (a double click on a cell that was not pressed first is taken as a press)
            QMouseEvent down(QEvent::MouseButtonPress, at, grid->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(grid->viewport(), &down);
            QMouseEvent up(QEvent::MouseButtonRelease, at, grid->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(grid->viewport(), &up);
            QMouseEvent twice(QEvent::MouseButtonDblClick, at, grid->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(grid->viewport(), &twice);
            wait(900);
            // (the four of this step stay; the one the double click opened is freed with its closing)
            editorsLeft = int(grid->findChildren<toModelEditor*>().size()) - 4;
            m_answersOwn = false;
            if (readOnly)
                readOnly->setChecked(was);
            if (!readOnly)
                looked = "no Read Only switch found";
        }
        // a new row: a NULL that was given goes in as NULL, a column nobody named gets its default
        QString defaults = "not tried", passed = "not tried", copied = "not tried";
        {
            const QString withDefault = m_pg ? "tora_key_default" : "TORA_KEY_DEFAULT";
            runAll({ dropOf(withDefault) });
            const QString made = runAll({ "create table " + withDefault + " (id integer primary key, name varchar(20) default 'dflt', qty integer default 3, "
                                          "twice integer generated always as (id * 2) " + (m_oracle ? "virtual)" : "stored)"),
                                          "insert into " + withDefault + " (id, name, qty) values (1, 'one', 1)" });
            if (made.isEmpty() && shows(withDefault, 1))
            {
                const QJsonObject asNull = call(QJsonObject { { "add", true }, { "values", QJsonObject { { "ID", "5" }, { "NAME", QJsonValue() } } } });
                waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() >= 2; }, 10);
                const QJsonObject unnamed = call(QJsonObject { { "add", true }, { "values", QJsonObject { { "ID", "6" } } } });
                commit();
                defaults = print(withDefault, "id", "coalesce(name, '<null>')")
                           + QString(" (posted %1, %2)").arg(asNull.value("posted").toBool()).arg(unnamed.value("posted").toBool());
                const auto holds = [&] { return print(withDefault, "id", m_pg ? "coalesce(name, '<null>') || '/' || coalesce(qty::text, '<null>')"
                                                                              : m_oracle ? "coalesce(name, '<null>') || '/' || coalesce(to_char(qty), '<null>')"
                                                                              : "concat(coalesce(name, '<null>'), '/', coalesce(qty, '<null>'))"); };
                const auto again = [&] { return waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1
                                                                       && rowOf("ID", "5") >= 0; }, 10); };
                // an editor opened on a cell and closed with nothing typed
                const auto pass = [&](int row, const QString &heading)
                {
                    const QModelIndex cell = grid->editModel()->index(row, column(heading));
                    QStyleOptionViewItem option;
                    QAbstractItemDelegate *delegate = grid->itemDelegateForIndex(cell);
                    QWidget *editor = delegate->createEditor(grid->viewport(), option, cell);
                    delegate->setEditorData(editor, cell);
                    delegate->setModelData(editor, grid->editModel(), cell);
                    delete editor;
                };
                // a row that holds NULLs (a text and a number): passing through its cells changes nothing
                runAll({ "update " + withDefault + " set qty = null where id = 5" });
                shows(withDefault, 3);
                again();
                pass(rowOf("ID", "5"), "NAME");
                pass(rowOf("ID", "5"), "QTY");
                const int waiting = grid->editModel()->changes().size();
                grid->revertChanges();
                // a new row: only its key typed, the other cells passed through, get their defaults
                grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "5"), column("ID")));
                grid->addRecord();
                const int fresh = grid->currentIndex().row();
                set(fresh, "ID", "7");
                pass(fresh, "NAME");
                pass(fresh, "QTY");
                const bool freshPosted = data->maybeSave();
                commit();
                passed = QString("changes waiting on the row read: %1; new row posted: %2; ").arg(waiting).arg(freshPosted) + holds();
                // a copy of the row with NULLs holds NULLs, not the defaults, and its computed column is the database's
                shows(withDefault, 4);
                again();
                grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "5"), column("ID")));
                grid->duplicateRecord();
                const int copy = grid->currentIndex().row();
                set(copy, "ID", "8");
                const bool copyPosted = data->maybeSave();
                commit();
                copied = QString("posted: %1; ").arg(copyPosted) + holds() + "; twice of 8: "
                         + otherSession("select twice from " + withDefault + " where id = 8");
            }
            else
                defaults = "the table could not be made or shown: " + made.simplified().left(120);
            runAll({ dropOf(withDefault) });
            shows(table, 2);
        }
        // PostgreSQL holds "Name" beside name: a column is the one written exactly
        QString cased = "not tried";
        if (m_pg)
        {
            runAll({ "drop table if exists tora_case_cols" });
            const QString made = runAll({ "create table tora_case_cols (id integer primary key, name varchar(20), \"Name\" varchar(20))",
                                          "insert into tora_case_cols values (1, 'lower', 'Mixed')" });
            if (made.isEmpty() && shows("tora_case_cols", 1))
            {
                const QJsonObject exact = call(QJsonObject { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "Name", "to Mixed" } } } });
                commit();
                waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() == 1; }, 10);
                const QJsonObject unclear = call(QJsonObject { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "NAME", "which" } } } });
                cased = otherSession("select name || '/' || \"Name\" from tora_case_cols")
                        + QString("; posted %1; NAME: %2").arg(exact.value("posted").toBool()).arg(unclear.value("error").toString().left(60));
            }
            else
                cased = "the table could not be made or shown: " + made.simplified().left(120);
            runAll({ "drop table if exists tora_case_cols" });
        }
        // Production: the user is asked first. What the user types into the
        // grid while the question stands is theirs: the yes then changes nothing
        QString gate = "not tried";
        {
            shows(table, 2);
            ready();
            QHash<QString, QVariant> typeSaid;
            {
                QSettings settings;
                settings.beginGroup("Assistant");
                for (const QString &key : settings.allKeys())
                    if (key.endsWith("/type") || key.endsWith("/database"))
                        typeSaid.insert(key, settings.value(key));
            }
            toAssistantPermissions production;
            production.type = toAssistantContext::Production;
            production.store(*m_connection);
            m_answersOwn = true;
            const auto answer = [&](bool typeFirst)
            {
                bool pressed = false;
                QTimer watch;
                connect(&watch, &QTimer::timeout, this, [&]
                {
                    QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                    if (pressed || !box || !box->property("assistantGate").toBool())
                        return;
                    pressed = true;
                    if (typeFirst)
                        set(rowOf("ID", "1"), "NAME", "meanwhile");
                    for (QAbstractButton *button : box->buttons())
                        if (button->text().remove('&') == "Change it")
                            button->click();
                });
                watch.start(100);
                const QJsonObject given = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "gated" } } } });
                watch.stop();
                return given;
            };
            const QJsonObject moved = answer(true);
            const bool kept = grid->editModel()->changes().size() == 1 && rowOf("NAME", "meanwhile") >= 0 && !data->hasUncommitted();
            const QString outsideThen = print(table, "id", "coalesce(name, '<null>')");
            grid->revertChanges();
            wait(300);
            ready();
            const QJsonObject plain = answer(false);
            const bool plainWaits = data->hasUncommitted();
            data->rollbackPosted();
            wait(600);
            m_answersOwn = false;
            {
                QSettings settings;
                settings.beginGroup("Assistant");
                for (const QString &key : settings.allKeys())
                    if (key.endsWith("/type") || key.endsWith("/database"))
                        settings.remove(key);
                for (auto each = typeSaid.cbegin(); each != typeSaid.cend(); ++each)
                    settings.setValue(each.key(), each.value());
            }
            gate = QString("typed meanwhile: %1; the user's change kept: %2; other sessions see gated: %3; a plain yes posts: %4, waits: %5")
                   .arg(moved.value("error").toString().left(60)).arg(kept).arg(outsideThen.contains("gated"))
                   .arg(plain.value("posted").toBool()).arg(plainWaits);
            ready();
        }
        // a row another session holds: said within seconds, the window not held for as long as that session waits
        // (a MySQL or MariaDB server started to end the whole transaction with
        // a wait is not told a wait: the statement is stopped from here)
        bool waitEndsAll = false;
        if (!m_pg && !m_oracle)
        {
            toConnectionSubLoan asks(*m_connection);
            toQuery option(asks, QString("select @@global.innodb_rollback_on_timeout"), toQueryParams());
            if (!option.eof())
            {
                const QString set = (QString)option.readValue();
                waitEndsAll = set.toInt() != 0 || set.compare("ON", Qt::CaseInsensitive) == 0;
            }
        }
        QString heldRow = "not tried";
        {
            shows(table, 2);
            ready();
            try
            {
                toConnectionSubLoan holder(*m_connection);
                {
                    toQuery lock(holder, QString("select id from %1 where id = 2 for update").arg(table), toQueryParams());
                    while (!lock.eof())
                        lock.readValue();
                }
                QElapsedTimer took;
                took.start();
                // the window lives meanwhile: a timer of its own goes on
                int ticks = 0;
                QTimer alive;
                connect(&alive, &QTimer::timeout, &alive, [&ticks] { ++ticks; });
                alive.start(100);
                const QJsonObject refused = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "held" } } } });
                const qint64 ms = took.elapsed();
                alive.stop();
                holder->rollback();
                heldRow = QString("the window's timers ran %1 times in %2 s (%3); ").arg(ticks).arg(ms / 1000.0, 0, 'f', 1)
                          .arg(ticks >= ms / 250 ? "alive" : "held");
                heldRow += QString("%1; in under 15 s: %2; other sessions see held: %3")
                          .arg(refused.value("error").toString().contains("Another session holds this row")
                               ? QString("said: Another session holds this row") : refused.value("error").toString().right(200)).arg(ms < 15000)
                          .arg(print(table, "id", "name").contains("held"));
                heldRow += QString("; the database said so: %1").arg(refused.value("error").toString().contains("the database gave up waiting for it"));
            }
            catch (const QString &said)
            {
                heldRow = "error: " + said;
            }
            if (grid->editModel())
                grid->revertChanges();
            heldRow += QString("; work left open in the tab: %1").arg(data->hasUncommitted());
            commit();
            // The held row again, after the tab has posted another row beside it:
            // it is still said to be held, not to have been changed by somebody.
            shows(table, 2);
            ready();
            QString besideHeld = "not tried";
            try
            {
                toConnectionSubLoan holder(*m_connection);
                {
                    toQuery lock(holder, QString("update %1 set name = 'theirs' where id = 2").arg(table), toQueryParams());
                    lock.eof();
                }
                const QJsonObject first = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "held" } } } });
                ready();
                const QJsonObject other = call(QJsonObject { { "key", QJsonObject { { "ID", "1" } } }, { "values", QJsonObject { { "NAME", "beside" } } } });
                wait(1500);
                ready();
                const QJsonObject second = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "held" } } } });
                holder->rollback();
                // The wait that ended cost the held row's change alone: what the
                // tab posted beside it is committed, and is in the table.
                // (a server may end the whole transaction with such a wait)
                const bool waits = data->hasUncommitted();
                if (grid->editModel())
                    grid->revertChanges();
                commit();
                wait(600);
                const bool stored = print(table, "id", "name").contains("beside");
                besideHeld = QString("first: %1; the row beside it posted: %2; again: %3; the row beside it waits for Commit: %4, and is stored by it: %5")
                             .arg(first.value("error").toString().contains("Another session holds this row") ? QString("held") : first.value("error").toString().right(120))
                             .arg(other.value("posted").toBool())
                             .arg(second.value("error").toString().contains("Another session holds this row") ? QString("held") : second.value("error").toString().right(160))
                             .arg(waits).arg(stored);
            }
            catch (const QString &said)
            {
                besideHeld = "error: " + said;
            }
            if (grid->editModel())
                grid->revertChanges();
            if (data->hasUncommitted())
                data->rollbackPosted();
            wait(600);
            step("Data tab: a held row is still said to be held after the tab posted the row beside it, and that row is kept and stored by Commit",
                 besideHeld == "first: held; the row beside it posted: 1; again: held; the row beside it waits for Commit: 1, and is stored by it: 1", besideHeld);
            shows(table, 2);
            ready();
        }
        // Another session has the whole table locked. No server limits that
        // wait where it is not a row's: the change, and a change of the key
        // (whose first statement is a plain read), are given up in seconds
        // all the same, and the words allow for the table.
        QString lockedTable = "not tried";
        {
            shows(table, 2);
            ready();
            try
            {
                toConnectionSubLoan holder(*m_connection);
                const auto hold = [&](const QString &sql)
                {
                    toQuery query(holder, sql, toQueryParams());
                    query.eof();
                };
                const bool my = !m_pg && !m_oracle;
                if (my)
                    hold("set session lock_wait_timeout = 5");
                // (each under a lock of its own: with the table locked the grid cannot read its rows again in between)
                qint64 first = 0;
                qint64 second = 0;
                const auto locked = [&](const QJsonObject &values, qint64 &ms)
                {
                    hold(m_oracle ? "lock table " + table + " in exclusive mode" : m_pg ? "lock table " + table + " in access exclusive mode"
                                  : "lock tables " + table + " write");
                    QElapsedTimer took;
                    took.start();
                    const QJsonObject answer = call(QJsonObject { { "key", QJsonObject { { "ID", "1" } } }, { "values", values } });
                    ms = took.elapsed();
                    if (my)
                        hold("unlock tables");
                    else
                        holder->rollback();
                    wait(600);
                    waitQuiet(15);
                    ready();
                    return answer;
                };
                const QJsonObject change = locked(QJsonObject { { "NAME", "locked" } }, first);
                const QJsonObject rekey = locked(QJsonObject { { "ID", "77" } }, second);
                if (my)
                    hold("set session lock_wait_timeout = default");
                const auto words = [](const QJsonObject &answer)
                {
                    const QString error = answer.value("error").toString();
                    return error.contains("Another session holds this row or has its table locked") ? QString("row or table")
                           : error.isEmpty() ? QString("no refusal") : error.right(140);
                };
                lockedTable = QString("a change: %1, in under 12 s: %2; a changed key: %3, in under 12 s: %4; work left open in the tab: %5")
                              .arg(words(change)).arg(first < 12000).arg(words(rekey)).arg(second < 12000).arg(data->hasUncommitted());
            }
            catch (const QString &said)
            {
                lockedTable = "error: " + said.left(200);
            }
            if (grid->editModel())
                grid->revertChanges();
            if (data->hasUncommitted())
                data->rollbackPosted();
            wait(600);
            lockedTable += "; other sessions see: " + print(table, "id", "name").left(40).replace("locked", "LOCKED").replace("77=", "SEVENTY-SEVEN=");
            shows(table, 2);
            ready();
        }
        // A first Post that is refused gives its session back, which is a step
        // of its own. When that step takes its time, the line that says it
        // waits does not stay over the reason.
        QString reasonStays = "not tried";
        {
            shows(table, 2);
            ready();
            QTimer giver;
            // (held from when the step comes to it, long enough for the line that says it waits)
            bool held = false;
            int heldFor = 0;
            connect(&giver, &QTimer::timeout, &giver, [&held, &heldFor]
            {
                if (!toTestBarrier::reached("post.giveback"))
                    return;
                held = true;
                if ((heldFor += 100) >= 1500)
                    toTestBarrier::open("post.giveback");
            });
            toTestBarrier::arm("post.giveback");
            const bool none = !data->hasUncommitted();
            giver.start(100);
            const QJsonObject taken = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "ID", "1" } } } });
            giver.stop();
            toTestBarrier::open("post.giveback");
            wait(400);
            const QString line = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
            const QString refusal = taken.value("error").toString().simplified();
            reasonStays = QString("nothing was posted before %1, giving the session back was held %2, the call was refused %3, the line shows %4")
                          .arg(none).arg(held).arg(!refusal.isEmpty())
                          .arg(line.contains("Posting: waiting") ? QString("that it waits") : line.isEmpty() ? QString("nothing")
                               : refusal.contains(line.left(30)) ? QString("the reason") : QString("something else"));
            reasonStays += " [" + line.left(80) + "] for [" + refusal.left(80) + "]";
            if (grid->editModel())
                grid->revertChanges();
            shows(table, 2);
            ready();
        }
        step("Data tab: after a refused first Post the reason stays in the status line when giving the session back takes its time",
             reasonStays.startsWith("nothing was posted before 1, giving the session back was held 1, the call was refused 1, the line shows the reason"),
             reasonStays);
        // A row that takes longer to read back than a write may wait for a
        // lock: the Post stands. Past the limit of a read it is refused, and
        // what was posted before it still waits for its Commit.
        QString slowRead = "not tried";
        {
            shows(table, 2);
            ready();
            const QString before = print(table, "id", "name");
            QTimer opener;
            opener.setSingleShot(true);
            connect(&opener, &QTimer::timeout, &opener, [] { toTestBarrier::open("post.readback"); });
            QString line;
            QTimer looker;
            looker.setSingleShot(true);
            connect(&looker, &QTimer::timeout, &looker, [&] { line = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString(); });
            // (the values for the comparison take longer to come than a lock is waited for)
            QTimer compared;
            compared.setSingleShot(true);
            connect(&compared, &QTimer::timeout, &compared, [] { toTestBarrier::open("post.compare"); });
            toTestBarrier::arm("post.compare");
            compared.start(10000);
            const QJsonObject wide = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "slow compare" } } } });
            compared.stop();
            toTestBarrier::open("post.compare");
            const bool widePosted = wide.value("posted").toBool() && data->hasUncommitted();
            if (data->hasUncommitted())
                data->rollbackPosted();
            wait(600);
            shows(table, 2);
            ready();
            toTestBarrier::arm("post.readback");
            opener.start(6000);
            looker.start(3000);
            const QJsonObject slow = call(QJsonObject { { "key", QJsonObject { { "ID", "1" } } }, { "values", QJsonObject { { "NAME", "slow line" } } } });
            opener.stop();
            looker.stop();
            toTestBarrier::open("post.readback");
            ready();
            slowRead = QString("compared for 10 s: posted %1; read back for 6 s: posted %2, waits for Commit %3, the grid shows it %4, the line said [%5]; ")
                       .arg(widePosted).arg(slow.value("posted").toBool()).arg(data->hasUncommitted()).arg(rowOf("NAME", "slow line") >= 0).arg(line);
            qputenv("TORA_TEST_POST_READ_WAIT", "2");
            toTestBarrier::arm("post.readback");
            opener.start(3000);
            const QJsonObject late = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "too slow" } } } });
            opener.stop();
            qunsetenv("TORA_TEST_POST_READ_WAIT");
            toTestBarrier::open("post.readback");
            wait(500);
            ready();
            slowRead += QString("past the limit: %1; the first still waits %2")
                        .arg(late.value("error").toString().contains("The database did not answer within 2 s")
                             ? QString("refused, the database did not answer") : QString(QJsonDocument(late).toJson(QJsonDocument::Compact)).right(200))
                        .arg(data->hasUncommitted());
            if (grid->editModel())
                grid->revertChanges();
            commit();
            // (the other row is whatever the cases before left in it)
            const QString stored = print(table, "id", "name");
            slowRead += QString("; stored: the first %1, the other as it was %2")
                        .arg(stored.startsWith("1=slow line,2=")).arg(stored.section(",2=", 1) == before.section(",2=", 1));
            shows(table, 2);
            ready();
        }
        // PostgreSQL: a trigger of the table refuses the change with the code
        // of a lock that was not had. That is its own refusal, in its words.
        QString ownWords = "not tried";
        if (m_pg)
        {
            runAll({ "drop trigger if exists tora_period_closed on " + table, "drop function if exists tora_period_closed()" });
            const QString made = runAll({ "create function tora_period_closed() returns trigger language plpgsql as "
                                          "$$ begin raise exception 'the period is closed' using errcode = '55P03'; end $$",
                                          "create trigger tora_period_closed before update on " + table + " for each row execute function tora_period_closed()" });
            shows(table, 2);
            ready();
            const QJsonObject closed = call(QJsonObject { { "key", QJsonObject { { "ID", "1" } } }, { "values", QJsonObject { { "NAME", "closed" } } } });
            ownWords = made + closed.value("error").toString().simplified();
            if (grid->editModel())
                grid->revertChanges();
            if (data->hasUncommitted())
                data->rollbackPosted();
            wait(600);
            runAll({ "drop trigger if exists tora_period_closed on " + table, "drop function if exists tora_period_closed()" });
            shows(table, 2);
            ready();
        }
        // The stop of a statement may take its time to be confirmed (a server
        // that looks for the request every few seconds, a slow line). The
        // session is kept meanwhile: the statement is refused, and what was
        // posted before it stays and is committed.
        QString lateStop = "not tried";
        {
            shows(table, 2);
            ready();
            const QJsonObject first = call(QJsonObject { { "key", QJsonObject { { "ID", "1" } } }, { "values", QJsonObject { { "NAME", "kept" } } } });
            const bool waited = first.value("posted").toBool() && data->hasUncommitted();
            ready();
            try
            {
                toConnectionSubLoan holder(*m_connection);
                toQuery lock(holder, QString("insert into %1 (id, name) values (99, 'theirs')").arg(table), toQueryParams());
                lock.eof();
                // (the request is held back for 6 s after it was to go out)
                QTimer watch, sender;
                sender.setSingleShot(true);
                connect(&sender, &QTimer::timeout, &sender, [] { toTestBarrier::open("post.cancel"); });
                connect(&watch, &QTimer::timeout, &watch, [&]
                {
                    if (!sender.isActive() && toTestBarrier::armed("post.cancel") && toTestBarrier::reached("post.cancel"))
                        sender.start(6000);
                });
                toTestBarrier::arm("post.cancel");
                watch.start(50);
                QElapsedTimer took;
                took.start();
                const QJsonObject late = call(QJsonObject { { "add", true }, { "values", QJsonObject { { "ID", "99" }, { "NAME", "late" } } } });
                const qint64 ms = took.elapsed();
                watch.stop();
                sender.stop();
                toTestBarrier::open("post.cancel");
                const bool still = data->hasUncommitted();
                holder->rollback();
                const QString error = late.value("error").toString();
                if (grid->editModel())
                    grid->revertChanges();
                commit();
                wait(600);
                const QString stored = print(table, "id", "name");
                lateStop = QString("the earlier post waited %1; the statement was refused %2, the session given up %3, after 10 to 20 s: %4; the earlier post "
                                   "still waits %5; Commit stored it %6, and no new row %7")
                           .arg(waited).arg(error.contains("was canceled")).arg(error.contains("isolated for rollback"))
                           .arg(ms >= 10000 && ms < 20000).arg(still).arg(stored.contains("kept")).arg(!stored.contains("late"));
                if (!lateStop.contains("after 10 to 20 s: 1"))
                    lateStop += QString(" (%1 ms)").arg(ms);
            }
            catch (const QString &said)
            {
                lateStop = "error: " + said.left(200);
            }
            if (data->hasUncommitted())
                data->rollbackPosted();
            wait(600);
            shows(table, 2);
            ready();
        }
        step("Data tab: a stop that the database confirms late, within the time TOra gives it, refuses the statement and keeps the session: what was "
             "posted before stays and is committed",
             lateStop == "the earlier post waited 1; the statement was refused 1, the session given up 0, after 10 to 20 s: 1; the earlier post "
                         "still waits 1; Commit stored it 1, and no new row 1", lateStop);
        // Both calls stay outstanding through the deadline. A different
        // window can take input, while this grid refuses a close or repost.
        // (The write is the one that waits: a new row under a key another
        // session has given and not committed.)
        {
            toConnectionSubLoan holder(*m_connection);
            toQuery lock(holder, QString("insert into %1 (id, name) values (99, 'theirs')").arg(table), toQueryParams());
            lock.eof();
            toTestBarrier::arm("post.cancel");
            toTestBarrier::arm("post.discarded");
            auto release = qScopeGuard([]
            {
                toTestBarrier::open("post.cancel");
                toTestBarrier::open("post.discarded");
            });
            QLineEdit other;
            QTimer input;
            // (the refusal's words reach the status line with the next events)
            bool refused = false;
            bool said = false;
            connect(&input, &QTimer::timeout, &other, [&]
            {
                if (!data->isEnabled() && other.text().isEmpty())
                {
                    refused = !data->maybeSave() && !data->mayClose();
                    QCoreApplication::postEvent(&other, new QKeyEvent(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, "x"));
                }
                else if (refused && !said)
                    said = m_window->statusBar()->currentMessage().contains("A Post is waiting for the database");
            });
            input.start(100);
            QElapsedTimer elapsed;
            elapsed.start();
            const auto answer = call(QJsonObject { { "add", true }, { "values", QJsonObject { { "ID", "99" }, { "NAME", "abandoned" } } } });
            input.stop();
            const auto ms = elapsed.elapsed();
            const bool guarded = refused && said;
            const bool detached = toTestBarrier::reached("post.cancel") && !toTestBarrier::reached("post.discarded")
                                  && !data->hasUncommitted() && data->isEnabled();
            toTestBarrier::open("post.cancel");
            holder->rollback();
            const bool discarded = waitUntil([] { return toTestBarrier::reached("post.discarded"); }, 10);
            toTestBarrier::open("post.discarded");
            const bool clean = !print(table, "id", "name").contains("abandoned");
            step("Data tab: input continues through a stuck cancel, and its session is discarded after both calls finish",
                 guarded && other.text() == "x" && detached && ms < 25000 && discarded && clean
                 && answer.value("error").toString().contains("isolated for rollback"),
                 QString("input %1, guarded %2, detached %3 after %4 ms, discarded %5, clean %6: %7")
                 .arg(other.text()).arg(guarded).arg(detached).arg(ms).arg(discarded).arg(clean).arg(answer.value("error").toString().right(240)));
            ready();
        }
        delete session.data();
        step("Data tab: a row that another session holds is not posted and is said so, without the window waiting for that session",
             heldRow.contains("Another session holds this row") && heldRow.contains("in under 15 s: 1; other sessions see held: 0")
             && heldRow.contains(QString("the database said so: %1").arg(!waitEndsAll))
             && heldRow.contains("(alive)") && heldRow.contains("work left open in the tab: 0"), heldRow);
        step("Data tab: with the table locked by another session a change and a change of the key are given up in seconds, and the words allow for the table",
             lockedTable.startsWith("a change: row or table, in under 12 s: 1; a changed key: row or table, in under 12 s: 1; work left open in the tab: 0")
             && !lockedTable.contains("LOCKED") && !lockedTable.contains("SEVENTY-SEVEN"), lockedTable);
        step("Data tab, PostgreSQL: a trigger's refusal with the code of a lock that was not had is shown in the trigger's words",
             !m_pg || (ownWords.contains("the period is closed") && !ownWords.contains("Another session holds")),
             ownWords.contains("the period is closed") ? ownWords.mid(ownWords.indexOf("the period is closed") - 60, 200) : ownWords.left(200));
        step("Data tab: a row whose values take longer to come than a lock is waited for, for the comparison or read back, is posted; past the limit of a read "
             "it is refused and the earlier post stays",
             slowRead == "compared for 10 s: posted 1; read back for 6 s: posted 1, waits for Commit 1, the grid shows it 1, the line said [Posting: reading the row back]; "
                         "past the limit: refused, the database did not answer; the first still waits 1; stored: the first 1, the other as it was 1", slowRead);
        step("Assistant, edit_grid_row on a Production connection: what the user types while the question stands is kept, and the yes changes nothing then",
             gate.startsWith("typed meanwhile: the Data tab changed while the user was asked") && gate.contains("kept: 1; other sessions see gated: 0")
             && gate.endsWith("a plain yes posts: 1, waits: 1"), gate);
        step("Assistant, edit_grid_row: of two columns whose names differ by case only, the one written is changed",
             !m_pg || (cased.startsWith("lower/to Mixed; posted 1; NAME: the Data tab has several columns named")), cased);
        step("Assistant, edit_grid_row: with a change of the user's waiting in the grid it changes nothing, posts nothing and drops nothing",
             userTyped && beside.contains("error") && besideTyped.contains("error") && besideRefused.contains("error") && userKept
             && !userOutside.contains("the user's") && !userOutside.contains("tool"),
             QString("the user's change still waits: %1; other sessions see [%2]; answers: %3 | %4").arg(userKept).arg(userOutside,
                     beside.value("error").toString().left(70), besideTyped.value("error").toString().left(40)));
        step("Data tab: a cell holding an empty text that is entered and left stays as it is; a cell the user empties becomes NULL",
             emptied && (m_oracle || untouched.startsWith("changes waiting: 0; the cell is NULL: 0")),
             QString("emptied by the user is NULL and waits: %1; entered and left: %2").arg(emptied).arg(untouched));
        step("Data tab, Read Only: a double click on a value of several lines opens it to be read, not changed",
             looked.contains("read-only") && looked.contains("hint: 1"), looked);
        step("Data tab: the large editor a double click opened is freed when it is closed, not kept until the grid goes",
             editorsLeft == 0, QString("editors of the grid left behind: %1").arg(editorsLeft));
        step("Data tab: a new row's value given as NULL is written as NULL, and a column nobody named gets its default",
             defaults.startsWith("1=one,5=<null>,6=dflt (posted 1, 1)"), defaults);
        step("Data tab: an editor opened on a NULL cell and closed with nothing typed writes nothing, in a row read and in a new one",
             passed.startsWith("changes waiting on the row read: 0; new row posted: 1; ")
             && passed.contains("5=<null>/<null>") && passed.contains("7=dflt/3"), passed);
        step("Data tab: a duplicated row holds the NULLs of its source, and a computed column is left to the database",
             copied.startsWith("posted: 1; ") && copied.contains("8=<null>/<null>") && copied.endsWith("twice of 8: 16"), copied);
        if (m_oracle)
        {
            // a date with month and day 0, as a program can store one: the row is read, the value says what it is
            runAll({ "begin execute immediate 'drop table tora_zero_date'; exception when others then null; end;" });
            const QString dated = runAll({ "create table tora_zero_date (id number primary key, d date)",
                                           "declare d date; begin dbms_stats.convert_raw_value(hextoraw('00000000000000'), d); "
                                           "insert into tora_zero_date values (1, d); insert into tora_zero_date values (2, date '2026-01-02'); end;" });
            const QString odd = otherSession("select d from tora_zero_date where id = 1");
            const QString sound = otherSession("select d from tora_zero_date where id = 2");
            runAll({ "drop table tora_zero_date" });
            step("Oracle: a stored date that is no date is shown as invalid, and the rows are read",
                 dated.isEmpty() && odd.startsWith("{invalid date") && sound.startsWith("2026"),
                 QString("made: [%1]; the odd one: %2; a sound one: %3").arg(dated.simplified().left(80), odd.left(60), sound.left(30)));
        }
        if (m_oracle)
        {
            // the Extents tab: one extent as a mark in its file, several as the stretches they take,
            // the list below and the drawing each showing what is chosen in the other
            const QString several = "TORA_EXTENT_TEST", single = "TORA_EXTENT_ONE";
            const QString made = runAll({ "create table " + several + " as select rpad('x', 2000, 'x') c from dual connect by level <= 2500",
                                          "create table " + single + " as select 1 n from dual" });
            browser->refresh();
            waitQuiet(20);
            const auto extentsOf = [&](const QString &table, toExtentView *&view, toResultTableView *&list)
            {
                view = nullptr;
                list = nullptr;
                // the page a step before left in front goes back there: openData looks for the Data tab
                for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    for (int i = 0; tabs->isVisible() && i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Data" && qobject_cast<toResultExtent*>(tabs->currentWidget()))
                            tabs->setCurrentIndex(i);
                toResultTableData *data = nullptr;
                toResultTableViewEdit *grid = nullptr;
                if (!openData(browser, table, data, grid))
                    return false;
                for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    for (int i = 0; tabs->isVisible() && i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Extents")
                            if (toResultExtent *extents = qobject_cast<toResultExtent*>(tabs->widget(i)))
                            {
                                tabs->setCurrentIndex(i);
                                view = extents->findChild<toExtentView*>();
                                list = extents->findChild<toResultTableView*>();
                            }
                if (!view || !list)
                    return false;
                waitUntil([&] { return view->summary().extents > 0; }, 30);
                view->grab();
                return true;
            };
            const auto press = [&](QWidget *on, const QPoint &at)
            {
                QMouseEvent down(QEvent::MouseButtonPress, at, on->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(on, &down);
                QMouseEvent up(QEvent::MouseButtonRelease, at, on->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(on, &up);
                on->grab();
            };
            const auto idOfRow = [](toResultTableView *list, int row)
            {
                for (int column = 0; column < list->model()->columnCount(); ++column)
                    if (list->model()->headerData(column, Qt::Horizontal).toString().remove(' ').remove('_').compare("extentid", Qt::CaseInsensitive) == 0)
                        return list->model()->index(row, column).data(Qt::EditRole).toString().toInt();
                return -1;
            };
            toExtentView *view = nullptr;
            toResultTableView *list = nullptr;
            QString said = made.isEmpty() ? QString() : "made: " + made.simplified().left(120);
            bool summed = false, linked = false, zooms = false, sized = true;
            if (extentsOf(several, view, list))
            {
                const toExtents::Summary all = view->summary();
                const QString truth = otherSession("select count(*) || ',' || sum(bytes) from user_extents where segment_name = '" + several + "'");
                summed = all.kind == toExtents::Kind::OneFile && list->model()->rowCount() == all.extents
                         && truth == QString("%1,%2").arg(all.extents).arg(all.bytes) && all.extents > 1;
                // a row of the list marks its extent in the drawing
                const int row = all.extents / 2;
                list->selectRow(row);
                wait(200);
                view->grab();
                const bool fromList = view->chosenExtent() == idOfRow(list, row);
                // a press on another extent in the drawing shows its row
                const int other = idOfRow(list, all.extents - 1);
                const QPoint at = view->extentAt(other);
                if (!at.isNull())
                    press(view, at);
                wait(200);
                const int rowNow = list->currentIndex().row();
                const bool fromDrawing = !at.isNull() && view->chosenExtent() >= 0 && idOfRow(list, rowNow) == view->chosenExtent()
                                         && view->chosenExtent() != idOfRow(list, row);
                linked = fromList && fromDrawing;
                // to the extent and back to the whole file
                const QRect zoom = view->control("Zoom to extent");
                if (!zoom.isEmpty())
                    press(view, zoom.center());
                const bool in = view->zoomed();
                const QRect whole = view->control("Whole file");
                if (!whole.isEmpty())
                    press(view, whole.center());
                zooms = in && !view->zoomed();
                // extents of several sizes: one of them chosen, then all again
                if (all.classes.size() > 1)
                {
                    const QString caption = QString("%1 \u00d7 %2").arg(toExtents::sizeText(all.classes.first().bytes), QLocale().toString(all.classes.first().count));
                    const QRect one = view->control(caption);
                    if (!one.isEmpty())
                        press(view, one.center());
                    const bool chosen = view->chosenSize() == all.classes.first().bytes;
                    const QRect every = view->control("All sizes");
                    if (!every.isEmpty())
                        press(view, every.center());
                    sized = chosen && view->chosenSize() == -1;
                }
                said += QString("%1: %2 extents of %3 sizes in %4 file(s), %5, the database says %6; file size known %7; \"%8\"; "
                                "list to drawing %9, drawing to list %10 (row %11); zoom %12; sizes %13")
                        .arg(several).arg(all.extents).arg(all.classes.size()).arg(all.files.size()).arg(toExtents::sizeText(all.bytes), truth)
                        .arg(!all.files.isEmpty() && all.files.first().known).arg(view->observation())
                        .arg(fromList).arg(fromDrawing).arg(rowNow).arg(zooms).arg(sized);
            }
            else
                said += several + ": no Extents tab";
            bool alone = false;
            if (extentsOf(single, view, list))
            {
                const toExtents::Summary one = view->summary();
                alone = one.kind == toExtents::Kind::Single && one.extents == 1 && view->controls().contains("Zoom to extent")
                        && !view->extentAt(view->summary().extents ? idOfRow(list, 0) : -1).isNull();
                said += QString("; %1: %2 extent, %3, controls %4").arg(single).arg(one.extents).arg(toExtents::sizeText(one.bytes), view->controls().join(", "));
            }
            else
                said += "; " + single + ": no Extents tab";
            {
                for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    for (int i = 0; tabs->isVisible() && i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Data" && qobject_cast<toResultExtent*>(tabs->currentWidget()))
                            tabs->setCurrentIndex(i);
            }
            runAll({ "drop table " + several + " purge", "drop table " + single + " purge" });
            step("Schema Browser, Extents: the extents are counted and summed as the database has them and drawn by what the object is; "
                 "a row of the list marks its extent, a press on an extent shows its row; zoom and the sizes are chosen and given up",
                 made.isEmpty() && summed && linked && zooms && sized && alone, said);
            waitQuiet(20);
        }
        step("Assistant, edit_grid_row: a row is changed and posted in the Data tab and waits for the user's commit; a refused row leaves nothing behind",
             changed.value("posted").toBool() && changed.contains("not_committed") && waits && !outside.contains("by the tool")
             && refused.contains("error") && !refused.value("posted").toBool() && clean
             && unknown.value("error").toString().contains("no column") && beyond.contains("error") && !after.contains("by the tool")
             && elsewhere && (!m_sheet || (toldLeft.contains("Still uncommitted in") && toldLeft.contains(m_sheet->windowTitle())
                                           && toldFromSheet.contains("Still uncommitted in")))
             && nulled.value("posted").toBool() && heldNull == "1=one,2=<null>"
             // (on Oracle the grid tells its rows apart by ROWID and knows no key columns to name)
             && onOne && (m_oracle || (keyId(byKey) == "1" && keyId(changed) == "2"))
             && crossed.value("error").toString().contains("does not hold") && !after.contains("by its key"),
             QString("with the SQL Editor in front Rollback is lit: %1 (%2); Rollback with both holding says \"%3\", from the SQL Editor \"%4\"").arg(elsewhere).arg(hint.left(80), toldLeft.left(120), toldFromSheet.left(120))
             + QString("; NULL: %1; by key: %2 on row 1: %3; crossed: %4")
             .arg("posted " + QString::number(nulled.value("posted").toBool()) + ", the table holds [" + heldNull + "]",
                  QString::fromUtf8(QJsonDocument(byKey).toJson(QJsonDocument::Compact)).left(120)).arg(onOne)
             .arg(crossed.value("error").toString().left(80))
             + QString("; ") + QString("changed: %1; waits: %2; other sessions see [%3]; refused: %4; grid clean: %5; unknown: %6; beyond: %7; after the rollback [%8]")
             .arg(QString::fromUtf8(QJsonDocument(changed).toJson(QJsonDocument::Compact)).left(120)).arg(waits).arg(outside)
             .arg(QString::fromUtf8(QJsonDocument(refused).toJson(QJsonDocument::Compact)).left(200)).arg(clean)
             .arg(unknown.value("error").toString().left(80), beyond.value("error").toString().left(60), after));
    }
    // 7. PostgreSQL: a trigger leaves a new row out without an error
    if (m_pg)
    {
        const QString stepName = "Data tab: a new row the table's trigger leaves out is not said to be posted, and the Post before it stays";
        // (a run that was cut here leaves the function: the table's drop takes the trigger only)
        runAll({ "drop function if exists tora_key_skip()" });
        problem = runAll({ "create function tora_key_skip() returns trigger language plpgsql as $$ begin if new.id = 99 then return null; end if; return new; end $$",
                           "create trigger tora_key_skip before insert on " + table + " for each row execute function tora_key_skip()" });
        if (problem.isEmpty() && fresh())
        {
            const bool a = set(rowOf("ID", "2"), "NAME", "prior") && post();
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "2"), column("NAME")));
            grid->addRecord();
            wait(300);
            const int added = rowOf("ID", "");
            const bool typed = set(added, "ID", "99") && set(rowOf("ID", "99"), "NAME", "skipped");
            const bool refused = !post();
            const QString heard = said();
            const bool still = grid->editModel()->changed();
            grid->revertChanges();
            commit();
            const QString stored = print(table, "id", "name");
            step(stepName, a && typed && refused && still && heard.contains("stored none") && stored == "1=one,2=prior",
                 QString("prior post: %1; typed: %2; refused: %3; row still in edit: %4; said: [%5]; the table holds [%6]")
                 .arg(a).arg(typed).arg(refused).arg(still).arg(heard.left(140), stored));
        }
        else
            step(stepName, false, "the trigger could not be made: " + problem.simplified().left(200));
        runAll({ "drop trigger if exists tora_key_skip on " + table, "drop function if exists tora_key_skip()" });
    }
    // 8. a key of two columns: the rows exchange a place in its second column
    problem = runAll({ "create table " + pair + " (a integer, b integer, name varchar(20), primary key (a, b))",
                       "insert into " + pair + " values (1, 1, 'x')", "insert into " + pair + " values (1, 2, 'y')" });
    if (problem.isEmpty() && shows(pair, 2))
    {
        const bool a = set(rowOf("B", "1"), "B", "5") && post();
        const bool b = set(rowOf("B", "2"), "B", "1") && post();
        const bool c = set(rowOf("B", "5"), "NAME", "moved") && post();
        const QString heard = said();
        commit();
        const QString stored = print(pair, "b", "name");
        step("Data tab: with a key of two columns, a row whose key was changed and posted is the row its next change reaches",
             a && b && c && stored == "1=y,5=moved", QString("posts: %1 %2 %3; the table holds [%4]; said: %5").arg(a).arg(b).arg(c).arg(stored, heard.left(160)));
    }
    else
        step("Data tab: with a key of two columns, a row whose key was changed and posted is the row its next change reaches", false,
             "the table could not be made or shown: " + problem.simplified().left(200));
    // 9. Oracle, PostgreSQL: the database itself refuses the commit, for a
    // constraint it looks at only then
    if (!m_mysql)
    {
        const QString stepName = "Data tab: a commit the database refuses for a deferred constraint is not followed by a Commit that says it worked";
        problem = runAll({ "create table " + defer + " (id integer primary key, u integer, constraint " + defer + "_u unique (u) deferrable initially deferred)",
                           "insert into " + defer + " values (1, 10)", "insert into " + defer + " values (2, 20)" });
        if (problem.isEmpty() && shows(defer, 2))
        {
            const bool a = set(rowOf("ID", "1"), "U", "20") && post();
            said();
            data->commitPosted();
            waitUntil([&] { return rowOf("U", "10") >= 0; }, 10);
            const QString first = said();
            const bool waits = data->hasPending();
            const bool reread = rowOf("U", "10") >= 0;
            data->commitPosted();
            wait(500);
            const QString second = said();
            const QString stored = print(defer, "id", "u");
            step(stepName, a && !waits && reread && first.contains("failed") && !second.contains("Committed") && stored == "1=10,2=20",
                 QString("posted: %1; still waiting: %2; grid read again: %3; said: [%4]; second Commit said: [%5]; the table holds [%6]")
                 .arg(a).arg(waits).arg(reread).arg(first.left(160), second.left(80), stored));
        }
        else
            step(stepName, false, "the table could not be made or shown: " + problem.simplified().left(200));
    }
    // Oracle: rows with LOB values. A duplicate holds what the LOBs hold,
    // or is not made; the memo editor's file holds the whole value, and a
    // save that fails leaves the file that was there.
    if (m_oracle)
    {
        const QString lobs = "TORA_KEY_LOB";
        const QString unit = QString::fromUtf8("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9" "ABCDEFGHIJKL");
        runAll({ dropOf(lobs) });
        const QString made = runAll({ "create table " + lobs + " (id integer primary key, doc clob, bin blob, name varchar2(20))",
                                      "declare c clob; begin dbms_lob.createtemporary(c, true); for i in 1 .. 10000 loop "
                                      "dbms_lob.writeappend(c, 16, unistr('\\00e9\\00e9\\00e9\\00e9ABCDEFGHIJKL')); end loop; "
                                      "insert into " + lobs + " values (1, c, hextoraw('CAFE0102'), 'a'); "
                                      "insert into " + lobs + " values (2, to_clob('one'), utl_raw.copies(hextoraw('AB'), 3000), 'b'); "
                                      "insert into " + lobs + " values (3, null, null, 'n'); "
                                      "insert into " + lobs + " values (4, empty_clob(), empty_blob(), 'e'); end;" });
        if (!made.isEmpty() || !shows(lobs, 4))
            step("Data tab: the table with LOB values", false, "it could not be made or shown: " + made.simplified().left(200));
        else
        {
            said();
            // the row with the long text and the short bytes
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "1"), column("ID")));
            grid->duplicateRecord();
            wait(500);
            const int copy = grid->currentIndex().row();
            const bool typed = copy == rowOf("NAME", "a") + 1
                               && grid->editModel()->setData(grid->editModel()->index(copy, column("ID")), "7", Qt::EditRole);
            const QString sourceShows = grid->editModel()->index(rowOf("NAME", "a"), column("DOC")).data(Qt::DisplayRole).toString().left(30);
            const bool posted = typed && post();
            const QString heard = said();
            commit();
            const QString same = otherSession("select count(*) from " + lobs + " a, " + lobs + " b where a.id = 1 and b.id = 7 "
                                              "and dbms_lob.compare(a.doc, b.doc) = 0 and dbms_lob.compare(a.bin, b.bin) = 0 "
                                              "and dbms_lob.getlength(a.doc) = 160000");
            step("Data tab: the duplicate of a row with a CLOB and a BLOB holds what they hold, and the row it was made from keeps its own",
                 typed && posted && same == "1" && !sourceShows.contains("deleted"),
                 QString("typed %1, posted %2, rows whose LOBs are those of the source: %3; the source's cell shows [%4]; said: %5")
                 .arg(typed).arg(posted).arg(same, sourceShows, heard.left(160)));
            // more bytes than a new row can be given: no copy, and nothing waits
            shows(lobs, 5);
            said();
            // LOBs that are NULL, and LOBs of no length: the copies are the same
            {
                QStringList notes;
                for (const auto &[from, id] : { std::pair<QString, QString>("n", "8"), std::pair<QString, QString>("e", "9") })
                {
                    grid->setCurrentIndex(grid->editModel()->index(rowOf("NAME", from), column("ID")));
                    grid->duplicateRecord();
                    wait(500);
                    const int made = grid->currentIndex().row();
                    const bool keyed = grid->editModel()->setData(grid->editModel()->index(made, column("ID")), id, Qt::EditRole);
                    const bool sent = keyed && post();
                    notes << QString("%1: typed %2, posted %3, said [%4]").arg(from).arg(keyed).arg(sent).arg(said().left(80));
                }
                commit();
                const QString kinds = otherSession("select listagg(id || ':' || case when doc is null then 'null' else to_char(dbms_lob.getlength(doc)) end"
                                                   " || ':' || case when bin is null then 'null' else to_char(dbms_lob.getlength(bin)) end, ' ')"
                                                   " within group (order by id) from " + lobs + " where id in (3, 4, 8, 9)");
                step("Data tab: the duplicate of a row whose LOBs are NULL has NULL, and of one whose LOBs have no length has empty LOBs",
                     kinds == "3:null:null 4:0:0 8:null:null 9:0:0", "the table holds " + kinds + "; " + notes.join("; "));
                shows(lobs, 7);
                said();
            }
            // more bytes than a literal holds: the database copies them
            {
                const int before = grid->editModel()->rowCount();
                grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "2"), column("ID")));
                grid->duplicateRecord();
                wait(500);
                const int made = grid->currentIndex().row();
                const bool keyed = grid->editModel()->rowCount() == before + 1
                                   && grid->editModel()->setData(grid->editModel()->index(made, column("ID")), "12", Qt::EditRole);
                const bool sent = keyed && post();
                const QString heard = said();
                commit();
                const QString whole = otherSession("select count(*) from " + lobs + " a, " + lobs + " b where a.id = 2 and b.id = 12 "
                                                   "and dbms_lob.compare(a.bin, b.bin) = 0 and dbms_lob.getlength(b.bin) > 2000");
                step("Data tab: a row whose BLOB is larger than a literal can hold is duplicated with all of it",
                     keyed && sent && whole == "1",
                     QString("rows %1 then %2, typed %3, posted %4, copies with the source's bytes: %5, said: %6").arg(before)
                     .arg(grid->editModel()->rowCount()).arg(keyed).arg(sent).arg(whole, heard.left(160)));
                // (the steps below count the rows)
                otherChange("delete from " + lobs + " where id = 12");
                shows(lobs, 7);
                said();
            }

            // the memo editor's Save to file
            QTemporaryDir folder;
            const auto fileOf = [&](const QString &name)
            {
                QFile file(folder.filePath(name));
                return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(no file)");
            };
            const auto save = [&](int row, const QString &heading, const QString &name)
            {
                QString box;
                qputenv("TORA_TEST_SAVE_FILE_AS", name.isEmpty() ? QByteArray("<cancel>") : folder.filePath(name).toUtf8());
                toModelEditor memo(grid, grid->editModel(), grid->editModel()->index(row, column(heading)), false, false);
                QTimer closer;
                connect(&closer, &QTimer::timeout, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *message = qobject_cast<QMessageBox*>(top); message && message->isVisible())
                        {
                            box += message->text().simplified();
                            message->accept();
                        }
                });
                closer.start(200);
                QMetaObject::invokeMethod(&memo, "saveFile");
                wait(300);
                closer.stop();
                qunsetenv("TORA_TEST_SAVE_FILE_AS");
                return box;
            };
            const QString textBox = save(rowOf("ID", "1"), "DOC", "doc.txt");
            const QString bytesBox = save(rowOf("ID", "2"), "BIN", "bin.dat");
            const QByteArray text = fileOf("doc.txt"), bytes = fileOf("bin.dat");
            step("Memo editor: Save to file writes the whole of a CLOB with letters of two bytes, and the whole of a BLOB",
                 textBox.isEmpty() && bytesBox.isEmpty() && text == unit.repeated(10000).toUtf8() && bytes == QByteArray(3000, char(0xAB)),
                 QString("the text file: %1 bytes of %2, the same to byte %3; the binary file: %4 bytes; said: %5 %6")
                 .arg(text.size()).arg(unit.repeated(10000).toUtf8().size())
                 .arg(std::mismatch(text.begin(), text.end(), unit.repeated(10000).toUtf8().begin(), unit.repeated(10000).toUtf8().end()).first - text.begin())
                 .arg(bytes.size()).arg(textBox.left(80), bytesBox.left(80)));
            // a read that fails, and Cancel in the dialog: the file that was there stays
            {
                QFile kept(folder.filePath("kept.txt"));
                if (kept.open(QIODevice::WriteOnly))
                    kept.write("the file that was there");
                kept.close();
                toTestBarrier::failNext("memo.save");
                m_seen.clear();
                m_awaited = "was not saved";
                QString failedBox = save(rowOf("ID", "1"), "DOC", "kept.txt");
                failedBox += m_seen.simplified();
                m_awaited.clear();
                const QByteArray afterFailure = fileOf("kept.txt");
                const QString canceledBox = save(rowOf("ID", "1"), "DOC", QString());
                const QStringList left = QDir(folder.path()).entryList(QDir::Files, QDir::Name);
                step("Memo editor: a Save to file that fails, or is canceled, leaves the file that was there and says what happened",
                     afterFailure == "the file that was there" && failedBox.contains("was not saved") && canceledBox.isEmpty()
                     && left == QStringList({ "bin.dat", "doc.txt", "kept.txt" }),
                     QString("after the failure the file holds [%1], said: %2; after Cancel said: [%3]; files there: %4")
                     .arg(QString::fromUtf8(afterFailure.left(40)), failedBox.left(140), canceledBox.left(60), left.join(" ")));
            }
        }
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        said();
        runAll({ dropOf(lobs) });
    }
    if (m_oracle)
    {
        // ---- long values cannot be compared: the database's mark of a row's last change stands in for them
        const QString marks = "TORA_KEY_MARK";
        runAll({ dropOf(marks) });
        // (two rows fill a block: rows 1 and 2 are stored together, row 9 far from them)
        const QString made = runAll({ "create table " + marks + " (id integer primary key, doc clob, name varchar2(20), pad varchar2(3000))",
                                      "insert into " + marks + " select level, 'as read ' || level, 'n' || level, rpad('x', 3000, 'x') from dual connect by level <= 9" });
        QStringList wrong;
        const auto docs = [&](const QString &ids)
        {
            return otherSession("select listagg(id || '=' || dbms_lob.substr(doc, 40, 1), ', ') within group (order by id) from " + marks
                                + " where id in (" + ids + ")");
        };
        // one case: what the tab does after somebody did `theirs`, whether it was posted, what was said and what the table holds
        const auto expect = [&](const char *what, bool posted, bool wanted, const QString &refusal, const QString &ids, const QString &holds)
        {
            const QString heard = said(), has = docs(ids);
            if (posted != wanted || has != holds || (!wanted && !heard.contains(refusal)))
                wrong << QString("%1: posted %2, the table holds [%3], said [%4]").arg(what).arg(posted).arg(has, heard.left(170));
            if (data && data->hasUncommitted())
                data->rollbackPosted();
            if (grid)
                grid->revertChanges();
            wait(300);
            said();
        };
        const auto erase = [&](const QString &id)
        {
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", id), column("NAME")));
            grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect);
            grid->deleteRecord();
            wait(300);
        };
        const QString refused = "which TOra cannot compare";
        if (!made.isEmpty() || !shows(marks, 9))
            wrong << "the table could not be made or shown: " + made.simplified().left(200);
        else
        {
            said();
            // nobody was there
            bool sent = set(rowOf("ID", "9"), "DOC", "mine 9") && post();
            commit();
            expect("nobody changed anything, the long value typed over", sent, true, QString(), "9", "9=mine 9");
            // the tab's own Commit moved the mark: read again, as a user is told to
            shows(marks, 9);
            said();
            // somebody stores another long value in the row
            otherChange("update " + marks + " set doc = 'SOMEBODY ELSE' where id = 1");
            sent = set(rowOf("ID", "1"), "DOC", "mine 1") && post();
            expect("somebody replaced the long value, typed over", sent, false, refused, "1", "1=SOMEBODY ELSE");
            sent = set(rowOf("ID", "1"), "DOC", QString()) && post();
            expect("somebody replaced the long value, emptied", sent, false, refused, "1", "1=SOMEBODY ELSE");
            erase("1");
            sent = post();
            expect("somebody replaced the long value, the row deleted", sent, false, refused, "1", "1=SOMEBODY ELSE");
            // another cell of that row writes nothing over the long value
            sent = set(rowOf("ID", "1"), "NAME", "mine") && post();
            const QString name = otherSession("select name from " + marks + " where id = 1");
            expect("somebody replaced the long value, another cell changed", sent && name == "n1", true, QString(), "1", "1=SOMEBODY ELSE");
            // a row stored far from the changed one
            sent = set(rowOf("ID", "8"), "DOC", "mine 8") && post();
            expect("a row far from the changed one, typed over", sent, true, QString(), "8", "8=as read 8");
            // twice before one Commit: the tab's own change moves no mark
            sent = set(rowOf("ID", "7"), "DOC", "first") && post() && set(rowOf("ID", "7"), "DOC", "second") && post();
            commit();
            expect("typed over twice before one Commit", sent, true, QString(), "7", "7=second");
            // a row the tab adds and changes before it commits
            shows(marks, 9);
            said();
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "5"), column("ID")));
            grid->duplicateRecord();
            wait(500);
            const int copy = grid->currentIndex().row();
            sent = grid->editModel()->setData(grid->editModel()->index(copy, column("ID")), "50", Qt::EditRole) && post()
                   && set(rowOf("ID", "50"), "DOC", "the copy's own") && post();
            commit();
            expect("a row added by the tab, its long value typed before Commit", sent, true, QString(), "50", "50=the copy's own");
            // after the tab's own Commit, without reading again: refused, and Refresh is the way on
            sent = set(rowOf("ID", "50"), "DOC", "again") && post();
            expect("after the tab's own Commit, not read again", sent, false, refused, "50", "50=the copy's own");
            shows(marks, 10);
            said();
            sent = set(rowOf("ID", "50"), "DOC", "again") && post();
            commit();
            expect("after the tab's own Commit and a Refresh", sent, true, QString(), "50", "50=again");
        }
        step("Data tab, Oracle: a long value somebody else stored since the rows were read is not typed over and does not go with its row; "
             "untouched rows, the tab's own rows and other cells are written", wrong.isEmpty(), wrong.join(" | "));
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        said();
        runAll({ dropOf(marks) });
    }
    {
        // ---- a grid that has more rows to read reads them after a Post and after a Commit
        const QString many = m_pg ? "tora_key_many" : "TORA_KEY_MANY";
        runAll({ dropOf(many) });
        QStringList rows;
        for (int i = 1; i <= 600; ++i)
            rows << QString("(%1, 'n%1')").arg(i);
        const QString made = runAll({ "create table " + many + " (id integer primary key, name varchar(20))",
                                      m_oracle ? "insert into " + many + " select level, 'n' || level from dual connect by level <= 600"
                                               : "insert into " + many + " values " + rows.join(", ") });
        QStringList wrong;
        // the table shown anew, some cells changed and posted, then all rows asked for: how many came
        const auto readOn = [&](const char *what, const std::function<bool()> &work)
        {
            browser->refresh();
            waitQuiet(15);
            if (!openData(browser, many, data, grid))
            {
                wrong << QString("%1: the Data tab did not open").arg(what);
                return;
            }
            data->refreshWarn();
            waitQuiet(15);
            waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() > 0; }, 10);
            const int first = grid->editModel()->rowCount();
            const bool worked = work();
            waitQuiet(15);
            grid->editModel()->readAll();
            waitUntil([&] { return grid->editModel()->rowCount() >= 600; }, 15);
            const int all = grid->editModel()->rowCount();
            if (first >= 600 || !worked || all != 600)
                wrong << QString("%1: %2 rows at first, the work done: %3, %4 rows after all were asked for, said [%5]")
                         .arg(what).arg(first).arg(worked).arg(all).arg(said().left(120));
            if (data && data->hasUncommitted())
                data->rollbackPosted();
            if (grid)
                grid->revertChanges();
            wait(300);
            said();
        };
        if (!made.isEmpty())
            wrong << "the table could not be made: " + made.simplified().left(200);
        else
        {
            readOn("a Post, then Commit", [&] { const bool sent = set(0, "NAME", "mine") && post(); commit(); return sent; });
            readOn("a Post, not committed", [&] { return set(0, "NAME", "mine too") && post(); });
            readOn("two Posts before a Commit", [&] { return set(0, "NAME", "first") && post() && set(1, "NAME", "second") && post(); });
        }
        step("Data tab: a table with more rows than the grid has read is read on after a Post, after a second Post and after a Commit",
             wrong.isEmpty(), wrong.join(" | "));
        // (the grid read the table again at the rollback and has rows to come: MySQL holds a DROP until that reader ends)
        if (grid)
            grid->slotStop();
        wait(300);
        runAll({ dropOf(many) });
    }
    if (m_oracle)
    {
        // ---- a value TOra does not read whole (an object, a VARRAY, ANYDATA, a geometry) goes by the database's mark as well
        const QString held = "TORA_KEY_HELD";
        runAll({ dropOf(held) });
        otherSession("create or replace type TORA_KEY_OT as object (n number)");
        // (a database without the geometry type has the table without that column)
        const QString columns = " (id integer primary key, name varchar2(20), list sys.odcinumberlist, thing TORA_KEY_OT, anything sys.anydata, "
                                "pad varchar2(3000)";
        const QString values = " select level, 'n' || level, sys.odcinumberlist(level), TORA_KEY_OT(level), sys.anydata.convertraw(hextoraw('AA')), "
                               "rpad('x', 3000, 'x')";
        const QString point = "mdsys.sdo_geometry(2001, null, mdsys.sdo_point_type(%1, 2, null), null, null)";
        QString made = runAll({ "create table " + held + columns + ", shape mdsys.sdo_geometry)",
                                "insert into " + held + values + ", " + point.arg("level") + " from dual connect by level <= 9" });
        const bool shaped = made.isEmpty();
        if (!shaped)
            made = runAll({ dropOf(held), "create table " + held + columns + ")", "insert into " + held + values + " from dual connect by level <= 9" });
        QStringList wrong;
        const auto expect = [&](const char *what, const QString &id, bool posted, bool wanted)
        {
            const QString heard = said(), has = otherSession("select count(*) from " + held + " where id = " + id);
            if (posted != wanted || has != "1" || (!wanted && !heard.contains("which TOra cannot compare")))
                wrong << QString("%1: posted %2, rows of that key in the table %3, said [%4]").arg(what).arg(posted).arg(has, heard.left(170));
            if (data && data->hasUncommitted())
                data->rollbackPosted();
            if (grid)
                grid->revertChanges();
            wait(300);
            said();
        };
        const auto erase = [&](const QString &id)
        {
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", id), column("NAME")));
            grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect);
            grid->deleteRecord();
            wait(300);
            return post();
        };
        if (!made.isEmpty() || !shows(held, 9))
            wrong << "the table could not be made or shown: " + made.simplified().left(200);
        else
        {
            said();
            // each of the two is known as a column whose values are not read, and no other is:
            // one of them alone would make the refusals below
            const auto &heads = grid->editModel()->headers();
            const QString unread = QString("LIST %1, THING %2, ANYTHING %3, SHAPE %4, NAME %5, PAD %6")
                                   .arg(heads.value(column("LIST")).unread).arg(heads.value(column("THING")).unread)
                                   .arg(heads.value(column("ANYTHING")).unread).arg(shaped ? heads.value(column("SHAPE")).unread : true)
                                   .arg(heads.value(column("NAME")).unread).arg(heads.value(column("PAD")).unread);
            if (unread != "LIST 1, THING 1, ANYTHING 1, SHAPE 1, NAME 0, PAD 0")
                wrong << "columns described as not read whole: " + unread;
            // (rows 1 and 2 are stored together, row 9 far from them; a delete that is posted is rolled back)
            expect("nobody changed anything, the row deleted", "9", erase("9"), true);
            otherChange("update " + held + " set list = sys.odcinumberlist(7, 8) where id = 1");
            expect("somebody stored another VARRAY, the row deleted", "1", erase("1"), false);
            shows(held, 9);
            said();
            otherChange("update " + held + " set thing = TORA_KEY_OT(77) where id = 5");
            expect("somebody stored another object, the row deleted", "5", erase("5"), false);
            const bool sent = set(rowOf("ID", "5"), "NAME", "mine") && post();
            expect("somebody stored another object, another cell changed", "5", sent, true);
            shows(held, 9);
            said();
            otherChange("update " + held + " set anything = sys.anydata.convertraw(hextoraw('BB')) where id = 7");
            expect("somebody stored another ANYDATA, the row deleted", "7", erase("7"), false);
            if (shaped)
            {
                shows(held, 9);
                said();
                otherChange("update " + held + " set shape = " + point.arg("50") + " where id = 3");
                expect("somebody stored another geometry, the row deleted", "3", erase("3"), false);
            }
        }
        step("Data tab, Oracle: a row whose object, VARRAY, ANYDATA or geometry somebody else replaced since the rows were read is not deleted; "
             "an untouched row is, and another cell of the row is written", wrong.isEmpty(),
             wrong.isEmpty() ? QString(shaped ? "with a geometry column" : "this database has no geometry type: run without that column") : wrong.join(" | "));
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        said();
        runAll({ dropOf(held) });
        otherSession("drop type TORA_KEY_OT");
    }
    if (m_oracle)
    {
        // ---- a date format changed in Preferences while TOra runs
        auto &settings = toConfigurationNewSingle::Instance();
        const QVariant dateWas = settings.option(ToConfiguration::Oracle::ConfDateFormat);
        const QVariant stampWas = settings.option(ToConfiguration::Oracle::ConfTimestampFormat);
        const QString started = m_connection->getTraits().sessionFormat(toConnectionTraits::DateFormat);
        const QString other = started.startsWith("MM") ? "DD/MM/YYYY HH24:MI:SS" : "MM/DD/YYYY HH24:MI:SS";
        settings.setOption(ToConfiguration::Oracle::ConfDateFormat, other);
        settings.setOption(ToConfiguration::Oracle::ConfTimestampFormat, other);
        QStringList seen;
        bool same = false;
        toConnection *later = nullptr;
        try
        {
            later = new toConnection(m_connection->connectionOptions());
            const auto one = [&](const QString &sql)
            {
                toConnectionSubLoan session(*later);
                toQuery query(session, sql, toQueryParams());
                return query.eof() ? QString() : query.readValue().displayData();
            };
            const QString session = one("select value from nls_session_parameters where parameter = 'NLS_DATE_FORMAT'");
            const QString stamp = one("select value from nls_session_parameters where parameter = 'NLS_TIMESTAMP_FORMAT'");
            const QString traits = later->getTraits().sessionFormat(toConnectionTraits::DateFormat);
            const QString read = one("select date '2026-03-04' from dual");
            const QString meant = one("select to_char(date '2026-03-04', '" + started + "') from dual");
            const QString stampRead = one("select timestamp '2026-03-04 00:00:00' from dual");
            const QString stampMeant = one("select to_char(timestamp '2026-03-04 00:00:00', '"
                                           + m_connection->getTraits().sessionFormat(toConnectionTraits::TimestampFormat) + "') from dual");
            same = session == started && traits == started && read == meant && stampRead == stampMeant;
            seen << "started with " + started << "the session has " + session << "written with " + traits << "March 4 reads " + read
                 << "meant " + meant << "the timestamp reads " + stampRead << "meant " + stampMeant << "its session format " + stamp;
        }
        catch (const QString &error)
        {
            seen << error.left(200);
        }
        delete later;
        settings.setOption(ToConfiguration::Oracle::ConfDateFormat, dateWas);
        settings.setOption(ToConfiguration::Oracle::ConfTimestampFormat, stampWas);
        step("Oracle: a date format changed in Preferences while TOra runs changes nothing before the next start: a connection opened afterwards "
             "reads, shows and writes dates in the one format TOra started with", same, seen.join("; "));
    }
    tidy();
}

bool toSmokeTest::openData(toBrowser *browser, const QString &table, toResultTableData *&data, toResultTableViewEdit *&grid, const QString &kind)
{
    // the table in the list: on the page of tables (a step before may have
    // left the browser on another kind), narrowed by the field, then chosen
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    toAssistantGui::setControl(browser, "browserObjectType", kind);
    waitQuiet(15);
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->setText(table);
    wait(400);
    waitQuiet(15);
    // the list may still be read (a table made a moment ago, a refresh)
    waitUntil([&]
    {
        for (QTableView *view : browser->findChildren<QTableView*>())
            if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view))
                for (int row = 0; row < view->model()->rowCount(); ++row)
                    if (!view->isRowHidden(row) && view->model()->index(row, 1).data().toString() == table)
                        return true;
        return false;
    }, 20);
    QTableView *list = nullptr;
    for (QTableView *view : browser->findChildren<QTableView*>())
        if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view) && !list)
            for (int row = 0; row < view->model()->rowCount() && !list; ++row)
                if (!view->isRowHidden(row) && view->model()->index(row, 1).data().toString() == table)
                {
                    view->setCurrentIndex(view->model()->index(row, 1));
                    view->selectRow(row);
                    list = view;
                }
    if (!list)
    {
        step("edit: find " + table + " in the Schema Browser", false, "it is not in the list of tables");
        return false;
    }
    waitQuiet(15);
    // (a browser that was just opened shows another tab of the table)
    for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
        for (int i = 0; i < tabs->count() && tabs->isVisible(); ++i)
            if (tabs->tabText(i).remove('&') == "Data" && tabs->currentIndex() != i)
            {
                tabs->setCurrentIndex(i);
                waitQuiet(15);
            }
    data = nullptr;
    for (toResultTableData *each : browser->findChildren<toResultTableData*>())
        if (each->isVisible())
            data = each;
    grid = data ? data->findChild<toResultTableViewEdit*>() : nullptr;
    const auto loaded = [&]()
    {
        for (int i = 0; i < 40; ++i)
        {
            wait(250);
            if (grid && grid->editModel() && grid->editModel()->rowCount() >= 1)
                return true;
        }
        return false;
    };
    if (!data || !grid || !loaded())
    {
        step("edit: the rows of " + table + " on the Data tab", false, !data ? "the Data tab does not show" : "no rows came");
        return false;
    }
    return true;
}

void toSmokeTest::binaryKeyTest(toBrowser *browser)
{
    // MySQL, MariaDB, PostgreSQL: a table whose key is bytes. Three keys that
    // are different as bytes: "A", "A" behind a byte-order mark, and a byte
    // that is no text at all. A change or a delete has to reach the one row.
    const QString table = m_pg ? "tora_bin_key" : "TORA_BIN_KEY";
    const QString stepName = "Data tab: with a key of bytes, a change and a delete reach the row meant and no other";
    m_doing = "edit " + table;
    otherSession("drop table if exists " + table);
    const QString print = m_pg
        ? "select string_agg(encode(k, 'hex') || '=' || name, ',' order by k) from " + table
        : "select group_concat(concat(lower(hex(k)), '=', name) order by k separator ',') from " + table;
    QString problem;
    try
    {
        toConnectionSubLoan session(*m_connection);
        toQuery make(session, m_pg ? "create table " + table + " (k bytea primary key, name varchar(20))"
                                   : "create table " + table + " (k varbinary(8) primary key, name varchar(20))", toQueryParams());
        make.eof();
        toQuery rows(session, m_pg
            ? "insert into " + table + " values ('\\x41', 'plain'), ('\\xefbbbf41', 'bom'), ('\\xff', 'ff')"
            : "insert into " + table + " values (x'41', 'plain'), (x'EFBBBF41', 'bom'), (x'FF', 'ff')", toQueryParams());
        rows.eof();
        session->commit();
    }
    catch (const QString &said)
    {
        problem = said;
    }
    const auto drop = [&] { otherSession("drop table if exists " + table); };
    const QString before = otherSession(print);
    if (!problem.isEmpty() || before != "41=plain,efbbbf41=bom,ff=ff")
    {
        step(stepName, false, "the table could not be made: " + problem + " " + before.left(200));
        drop();
        return;
    }
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        drop();
        return;
    }
    for (int i = 0; i < 20 && grid->editModel()->rowCount() < 3; ++i)
        wait(250);
    int nameColumn = -1;
    for (int c = 0; c < grid->editModel()->columnCount(); ++c)
        if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().toUpper() == "NAME")
            nameColumn = c;
    const auto rowOf = [&](const QString &name)
    {
        for (int r = 0; r < grid->editModel()->rowCount(); ++r)
            if (grid->editModel()->index(r, nameColumn).data(Qt::EditRole).toString() == name)
                return r;
        return -1;
    };
    QStringList said;
    // each of the three rows changed by itself, posted and committed
    for (const QString &name : { QString("bom"), QString("ff"), QString("plain") })
    {
        const int row = rowOf(name);
        if (nameColumn < 0 || row < 0)
        {
            said << name + ": not in the grid";
            continue;
        }
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        grid->setCurrentIndex(grid->editModel()->index(row, nameColumn));
        grid->editModel()->setData(grid->editModel()->index(row, nameColumn), name + " edited", Qt::EditRole);
        data->save();
        waitUntil([&] { return !grid->editModel()->changed(); }, 10);
        data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 10);
        waitQuiet(15);
        if (m_window && m_window->statusBar() && !m_window->statusBar()->currentMessage().isEmpty())
            said << name + ": " + m_window->statusBar()->currentMessage().simplified().left(120);
        data->refreshWarn();
        waitQuiet(15);
    }
    const QString changed = otherSession(print);
    // the row of the byte that is no text, deleted
    {
        const int row = rowOf("ff edited") >= 0 ? rowOf("ff edited") : rowOf("ff");
        if (row >= 0)
        {
            grid->setCurrentIndex(grid->editModel()->index(row, nameColumn));
            grid->selectRow(row);
            grid->deleteRecord();
            data->save();
            waitUntil([&] { return !grid->editModel()->changed(); }, 10);
            data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 10);
            waitQuiet(15);
        }
    }
    const QString deleted = otherSession(print);
    step(stepName,
         changed == "41=plain edited,efbbbf41=bom edited,ff=ff edited" && deleted == "41=plain edited,efbbbf41=bom edited",
         QString("after the three changes: [%1]; after the delete: [%2]; said: %3").arg(changed, deleted, said.join("; ")));
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(500);
    drop();
}

// MySQL, MariaDB, PostgreSQL: none of the Data tab's editors hands back less
// of a text than it was given.
void toSmokeTest::editWholeTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_edit_whole" : "TORA_EDIT_WHOLE";
    m_doing = "edit " + table;
    const int length = 40000;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, note text, other varchar(20))");
    otherSession(QString("insert into " + table + " values (1, concat(repeat('x', %1), 'E'), 'old')").arg(length - 1));
    const QString held = "select concat(length(note), '/', other, '/', right(note, 1)) from " + table;
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        otherSession("drop table " + table);
        return;
    }
    const auto column = [&](const QString &heading)
    {
        for (int c = 0; c < grid->editModel()->columnCount(); ++c)
            if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().compare(heading, Qt::CaseInsensitive) == 0)
                return c;
        return -1;
    };
    QModelIndex cell = grid->editModel()->index(0, column("note"));
    const auto text = [&]() { return cell.data(Qt::EditRole).toString(); };
    const bool read = text().size() == length;
    // Cancel edit, as the button does it: the rows are read again
    const auto cancel = [&]()
    {
        data->cancelEdit();
        waitQuiet(15);
        cell = grid->editModel()->index(0, column("note"));
    };

    // in its cell: one character changed, as the keys do it
    {
        QStyleOptionViewItem option;
        QAbstractItemDelegate *delegate = grid->itemDelegateForIndex(cell);
        QWidget *editor = delegate->createEditor(grid->viewport(), option, cell);
        delegate->setEditorData(editor, cell);
        if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
            for (const QKeyCombination key : { lineKey(QKeySequence::MoveToStartOfLine), QKeyCombination(Qt::Key_Delete), QKeyCombination(Qt::Key_Z) })
            {
                QKeyEvent press(QEvent::KeyPress, key.key(), key.keyboardModifiers(), key.key() == Qt::Key_Z ? QString("z") : QString());
                QApplication::sendEvent(line, &press);
            }
        delegate->setModelData(editor, grid->editModel(), cell);
        delete editor;
    }
    const QString changed = text();
    step("Data tab: a text of 40,000 characters with one character changed in its cell is written back whole",
         read && changed.size() == length && changed.startsWith("zx") && changed.endsWith("xE"),
         QString("read %1 characters; after the change %2, begins [%3], ends [%4]").arg(read ? length : int(text().size())).arg(changed.size())
         .arg(changed.left(3), changed.right(3)));
    cancel();

    // by the key that edits a cell: the large editor, which has room for it
    {
        qsizetype shown = -1;
        m_answersOwn = true;
        QTimer::singleShot(600, this, [&shown]
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toModelEditor *memo = qobject_cast<toModelEditor*>(top))
                {
                    if (QsciScintilla *editor = memo->findChild<QsciScintilla*>())
                        shown = editor->text().size();
                    memo->reject();
                }
        });
        grid->setFocus();
        grid->setCurrentIndex(cell);
        QKeyEvent press(QEvent::KeyPress, editKey(), Qt::NoModifier);
        QApplication::sendEvent(grid, &press);
        wait(900);
        m_answersOwn = false;
        const bool inPlace = grid->indexWidget(cell) != nullptr;
        step("Data tab: the key that edits a cell opens the large editor for a text longer than a line editor is made for",
             shown == length && !inPlace, QString("the large editor held %1 characters; an editor in the cell: %2").arg(shown).arg(inPlace));
        // (an editor left open in the cell would be committed by what follows)
        if (QWidget *open = grid->indexWidget(cell))
        {
            QKeyEvent leave(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(open, &leave);
        }
        grid->setCurrentIndex(grid->editModel()->index(0, column("other")));
        cancel();
    }

    // the single record view: one field typed and left writes that field, and the long text beside it stays as it is
    {
        QAction *single = nullptr;
        for (QAction *action : data->findChildren<QAction*>())
            if (action->isCheckable() && action->toolTip().startsWith("Single record view"))
                single = action;
        if (single)
            single->setChecked(true);
        wait(300);
        toResultRecord *view = data->findChild<toResultRecord*>();
        const auto line = [&](const char *heading) { return view ? view->lines()->index(view->lines()->lineOf(column(heading)), 0) : QModelIndex(); };
        const QModelIndex other = line("other"), note = line("note");
        const qsizetype inForm = note.isValid() ? note.data(Qt::EditRole).toString().size() : -1;
        if (other.isValid())
        {
            // typed over with the keys: the first opens the line's editor, which gets the rest, and left
            view->setFocus();
            view->setCurrentIndex(other);
            const auto to = [&]() -> QWidget* { QLineEdit *editor = view->viewport()->findChild<QLineEdit*>(); return editor ? static_cast<QWidget*>(editor) : view; };
            for (const QChar c : QString("new"))
            {
                QKeyEvent press(QEvent::KeyPress, Qt::Key_A + (c.toUpper().unicode() - 'A'), Qt::NoModifier, QString(c));
                QApplication::sendEvent(to(), &press);
            }
            QKeyEvent leave(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString("\r"));
            QApplication::sendEvent(to(), &leave);
        }
        wait(300);
        const qsizetype waiting = grid->editModel()->changes().size();
        const qsizetype after = text().size();
        if (single)
            single->setChecked(false);
        wait(300);
        data->save();
        waitUntil([&] { return !grid->editModel()->changed(); }, 15);
        data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = otherSession(held);
        step("Data tab, single record view: a field typed and left writes that field alone, and a long text beside it stays whole",
             single && other.isValid() && inForm == length && waiting == 1 && after == length && stored == QString("%1/new/E").arg(length),
             QString("the view's line held %1 characters; changes waiting %2; the text then %3; the table holds [%4]")
             .arg(inForm).arg(waiting).arg(after).arg(stored));
    }
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// The mouse and the keys as the window system delivers them (what QTest's
// functions call), declared as Qt's qtestmouse.h and qtestkeyboard.h declare them
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *window, const QPointF &local, const QPointF &global, Qt::MouseButtons state, Qt::MouseButton button,
                                      QEvent::Type type, Qt::KeyboardModifiers mods, int timestamp);
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *window, QEvent::Type type, int key, Qt::KeyboardModifiers modifiers, const QString &text, bool autorepeat,
                                    ushort count);

namespace
{
    // The parts of the Data tab that the steps of the single record view work with
    struct RecordForm
    {
        toResultTableData *data = nullptr;
        toResultTableViewEdit *grid = nullptr;
        QAction *single = nullptr;

        RecordForm(toResultTableData *d, toResultTableViewEdit *g) : data(d), grid(g)
        {
            for (QAction *action : data->findChildren<QAction*>())
                if (action->isCheckable() && action->toolTip().startsWith("Single record view"))
                    single = action;
        }
        QAction *act(const QString &begins) const
        {
            for (QAction *action : data->findChildren<QAction*>())
                if (action->text().startsWith(begins) || action->toolTip().startsWith(begins))
                    return action;
            return nullptr;
        }
        int column(const QString &heading) const
        {
            if (grid->editModel())
                for (int c = 0; c < grid->editModel()->columnCount(); ++c)
                    if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().compare(heading, Qt::CaseInsensitive) == 0)
                        return c;
            return -1;
        }
        int rowOf(const QString &heading, const QString &value) const
        {
            if (grid->editModel())
                for (int r = 0; r < grid->editModel()->rowCount(); ++r)
                    if (grid->editModel()->index(r, column(heading)).data(Qt::EditRole).toString() == value)
                        return r;
            return -1;
        }
        QVariant value(int row, const QString &heading) const { return grid->editModel()->index(row, column(heading)).data(Qt::UserRole); }
        // the single record view, the line of a column in it, and what the line shows
        toResultRecord *record() const { return data->findChild<toResultRecord*>(); }
        QModelIndex line(const QString &heading) const
        {
            toResultRecord *view = record();
            const int at = view ? view->lines()->lineOf(column(heading)) : -1;
            return at < 0 ? QModelIndex() : view->lines()->index(at, 0);
        }
        QString shown(const QString &heading) const
        {
            const QModelIndex cell = line(heading);
            return !cell.isValid() ? QString("?") : cell.data(Qt::UserRole).isNull() ? QString("NULL") : cell.data(Qt::EditRole).toString();
        }
        // the form on the row that holds value under heading
        bool show(const QString &heading, const QString &found)
        {
            if (!single)
                return false;
            single->setChecked(false);
            const int row = rowOf(heading, found);
            if (row < 0)
                return false;
            grid->setCurrentIndex(grid->editModel()->index(row, column(heading)));
            single->setChecked(true);
            return true;
        }
        // The mouse and the keys from here on as the window system delivers
        // them: the widget under the pointer gets the click and the focus,
        // and the keys go to whatever holds the focus then.
        QWidget *window() const { return data->window(); }
        void awake() const
        {
            if (QApplication::activeWindow() != window())
            {
                window()->activateWindow();
                if (window()->windowHandle())
                    window()->windowHandle()->requestActivate();
                QApplication::processEvents();
            }
        }
        static int &clock()
        {
            static int stamp = 0;
            return stamp;
        }
        // two presses on one place, as near in time as a double click's
        void doubleClick(QWidget *on, QPoint at) const
        {
            int &stamp = clock();
            awake();
            QApplication::processEvents();
            QWindow *native = window()->windowHandle();
            if (!native)
                return;
            const QPoint local = on->mapTo(window(), at);
            const QPoint global = on->mapToGlobal(at);
            stamp += 1000;
            for (int press = 0; press < 2; ++press)
            {
                qt_handleMouseEvent(native, local, global, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::NoModifier, stamp);
                QApplication::processEvents();
                stamp += 50;
                qt_handleMouseEvent(native, local, global, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier, stamp);
                QApplication::processEvents();
                stamp += 70;
            }
        }
        void click(QWidget *on, QPoint at) const
        {
            int &stamp = clock();
            awake();
            for (QWidget *up = on->parentWidget(); up; up = up->parentWidget())
                if (QScrollArea *area = qobject_cast<QScrollArea*>(up))
                    area->ensureWidgetVisible(on);
            QApplication::processEvents();
            QWindow *native = window()->windowHandle();
            if (!native)
                return;
            const QPoint local = on->mapTo(window(), at);
            const QPoint global = on->mapToGlobal(at);
            // A click goes to what lies at its place. Where that is not the
            // widget meant (hidden, or under another), nothing is pressed:
            // the keyboard goes there, as far as it can.
            if (QWidget *met = window()->childAt(local); met != on && !(met && on->isAncestorOf(met)))
            {
                on->setFocus(Qt::MouseFocusReason);
                QApplication::processEvents();
                return;
            }
            // (far enough apart in time to be two clicks and no double click)
            stamp += 1000;
            qt_handleMouseEvent(native, local, global, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::NoModifier, stamp);
            QApplication::processEvents();
            stamp += 50;
            qt_handleMouseEvent(native, local, global, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier, stamp);
            QApplication::processEvents();
        }
        void click(QCheckBox *box) const
        {
            QStyleOptionButton option;
            option.initFrom(box);
            click(box, box->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, box).center());
        }
        void click(QLineEdit *edit) const { click(edit, edit->rect().center()); }
        // the line of a column clicked, as the mouse does it
        void clickLine(const QString &heading) const
        {
            toResultRecord *view = record();
            const QModelIndex cell = line(heading);
            if (!view || !cell.isValid())
                return;
            view->scrollTo(cell);
            QApplication::processEvents();
            click(view->viewport(), view->visualRect(cell).center());
        }
        void key(int code, const QString &text = QString(), Qt::KeyboardModifiers with = Qt::NoModifier) const
        {
            awake();
            QWindow *native = window()->windowHandle();
            if (!native)
                return;
            qt_handleKeyEvent(native, QEvent::KeyPress, code, with, text, false, 1);
            qt_handleKeyEvent(native, QEvent::KeyRelease, code, with, text, false, 1);
            QApplication::processEvents();
        }
        // letters, after what the field holds
        void keys(const QString &text) const
        {
            const QKeyCombination end = lineKey(QKeySequence::MoveToEndOfLine);
            key(end.key(), QString(), end.keyboardModifiers());
            for (const QChar c : text)
                key(c.isDigit() ? Qt::Key_0 + c.digitValue() : Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
        }
        // the form on a row of the grid
        bool showRow(int row)
        {
            if (!single || row < 0)
                return false;
            single->setChecked(false);
            grid->setCurrentIndex(grid->editModel()->index(row, column("a")));
            single->setChecked(true);
            return true;
        }
        // the line clicked and typed over with the keys; left with Return, or not left
        void typeLine(const QString &heading, const QString &text, bool leave = true) const
        {
            clickLine(heading);
            for (const QChar c : text)
                key(c.isDigit() ? Qt::Key_0 + c.digitValue() : Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
            // (Return on a line that did not open is the key that edits it, where the system has it so)
            const toResultRecord *view = record();
            if (leave && view && view->indexWidget(line(heading)))
                key(Qt::Key_Return, "\r");
        }
    };
}

// The steps of the single record view alone, in a Schema Browser of their own;
// or only those of rows and cells nobody chose
// MySQL and MariaDB with NO_BACKSLASH_ESCAPES in the session: a backslash in
// a text is itself there. What TOra writes into a statement is written for
// the session that reads it: the text stored is the text given, and a key
// with a backslash finds its own row.
void toSmokeTest::backslashModeTest(toBrowser *browser)
{
    if (!m_mysql)
        return;
    m_doing = "a session that reads a backslash as itself";
    const QString binds = "MySQL with NO_BACKSLASH_ESCAPES in the session: a text given for a bind is stored as it is, backslashes, line breaks and quotes";
    const QString tab = "MySQL with NO_BACKSLASH_ESCAPES in the session: the Data tab stores a backslash as one, and changes and deletes the row whose key has one, "
                        "not the row whose key has two";
    const QString table = "TORA_SLASH_MODE";
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (ID varchar(20) primary key, PATH varchar(80), NOTE varchar(20)) engine = InnoDB");
    const auto gone = qScopeGuard([&] { otherSession("drop table if exists " + table); });
    // written without a backslash, so that both ways of reading give the same rows
    otherChange("insert into " + table + " values (concat('a', char(92), 'b'), 'one', 'single')");
    otherChange("insert into " + table + " values (concat('a', char(92), char(92), 'b'), 'two', 'double')");
    otherChange("insert into " + table + " values ('plain', 'three', 'plain')");
    const auto holds = [&]() { return otherSession("select group_concat(concat(NOTE, '=', ID, '=', PATH) order by NOTE separator ' | ') from " + table); };
    // every session the connection lends: one more than it keeps, all at once
    const auto everySession = [&](const QString &sql) -> QString
    {
        const int kept = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::CachedConnectionsInt).toInt();
        std::vector<std::unique_ptr<toConnectionSubLoan>> lent;
        QStringList modes;
        try
        {
            for (int i = 0; i <= kept; ++i)
            {
                lent.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                toQuery set(*lent.back(), sql, toQueryParams());
                set.eof();
                toQuery query(*lent.back(), "select @@session.sql_mode like '%NO_BACKSLASH_ESCAPES%'", toQueryParams());
                modes << (query.eof() ? QString("?") : (QString) query.readValue());
                while (!query.eof())
                    query.readValue();
                modes.last() += QString("/%1").arg((*lent.back())->textModes());
            }
        }
        catch (const QString &problem)
        {
            return "error: " + problem.left(160);
        }
        return modes.join(",");
    };
    const QString on = everySession("set session sql_mode = concat(@@session.sql_mode, ',NO_BACKSLASH_ESCAPES')");
    const auto back = qScopeGuard([&] { everySession("set session sql_mode = replace(@@session.sql_mode, ',NO_BACKSLASH_ESCAPES', '')"); });
    // the server has it on in each, and TOra knows
    bool allOn = !on.startsWith("error");
    for (const QString &one : on.split(','))
    {
        const int known = one.section('/', 1).toInt();
        allOn = allOn && one.section('/', 0, 0) == "1" && (known & toScriptSplit::NoBackslashEscapes) && !(known & toScriptSplit::ModesUnknown);
    }

    // ---- a bind, as the import and the tools send it
    const QString path = "D:\\new\\table", lines = "one\ntwo\r\nthree", quoted = "say \"it's\" \\";
    QString sent;
    try
    {
        toConnectionSubLoan loan(*m_connection);
        for (const auto &row : { std::pair<QString, QString> { "path", path }, { "lines", lines }, { "quoted", quoted } })
        {
            toQuery insert(loan, "insert into " + table + " (ID, PATH, NOTE) values (:id<char[40]>, :path<char[100]>, 'bind')",
                           toQueryParams() << toQValue(row.first) << toQValue(row.second));
            insert.eof();
        }
        loan->commit();
    }
    catch (const QString &problem)
    {
        sent = problem;
    }
    const auto stored = [&](const QString &id) { return otherSession("select hex(PATH) from " + table + " where ID = '" + id + "'"); };
    const auto hex = [](const QString &text) { return QString::fromLatin1(text.toUtf8().toHex().toUpper()); };
    QStringList wrong;
    if (!sent.isEmpty())
        wrong << "the inserts: " + sent.left(160);
    if (stored("path") != hex(path))
        wrong << "the path is stored as " + QString::fromUtf8(QByteArray::fromHex(stored("path").toLatin1()));
    if (stored("lines") != hex(lines))
        wrong << "the three lines are stored as " + stored("lines");
    if (stored("quoted") != hex(quoted))
        wrong << "the quotes are stored as " + QString::fromUtf8(QByteArray::fromHex(stored("quoted").toLatin1()));
    if (!allOn)
        wrong << "the mode in the sessions (on/modes TOra knows): " + on;
    step(binds, wrong.isEmpty(), wrong.isEmpty() ? "sessions: " + on : wrong.join(" | "));
    otherChange("delete from " + table + " where NOTE = 'bind'");

    // ---- the Data tab
    wrong.clear();
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        step(tab, false, "the Data tab did not open");
        return;
    }
    RecordForm form(data, grid);
    waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == 3; }, 15);
    const auto post = [&]()
    {
        data->maybeSave();
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
    };
    // a path typed into a cell of a plain row
    int at = form.rowOf("note", "plain");
    if (at >= 0)
    {
        grid->setCurrentIndex(grid->editModel()->index(at, form.column("path")));
        grid->editModel()->setData(grid->editModel()->index(at, form.column("path")), path, Qt::EditRole);
    }
    post();
    // the row whose key has one backslash: changed
    at = form.rowOf("note", "single");
    if (at >= 0)
    {
        grid->setCurrentIndex(grid->editModel()->index(at, form.column("path")));
        grid->editModel()->setData(grid->editModel()->index(at, form.column("path")), "changed", Qt::EditRole);
    }
    post();
    const QString changed = holds();
    const QString said = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage().simplified() : QString();
    if (changed != "double=a\\\\b=two | plain=plain=" + path + " | single=a\\b=changed")
        wrong << "after a path typed and the row a\\b changed: [" + changed + "] " + said.left(120);
    // and deleted
    at = form.rowOf("note", "single");
    if (QAction *remove = form.act("Delete current record from table"); remove && at >= 0)
    {
        grid->setCurrentIndex(grid->editModel()->index(at, form.column("path")));
        grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect);
        remove->trigger();
        wait(300);
    }
    post();
    const QString deleted = holds();
    if (deleted != "double=a\\\\b=two | plain=plain=" + path)
        wrong << "after the row a\\b deleted: [" + deleted + "]";
    const QString still = everySession("select 1");
    step(tab, wrong.isEmpty(), wrong.isEmpty() ? QString("[%1], then [%2]; sessions afterward: %3").arg(changed, deleted, still) : wrong.join(" | "));
}

// Oracle: the rows of a table in an extracted script. Every value is written
// by its type, as "SQL" in Copy As writes it: a LOB with its content, a text
// with line ends in a form SQL*Plus does not cut into statements, a column
// that is INVISIBLE too. Judged by what the table holds after the script ran.
void toSmokeTest::extractRowsTest()
{
    if (!m_oracle)
        return;
    m_doing = "the rows of an extracted script";
    const QString whole = "Schema extract, Oracle: the rows come back whole from the script: a CLOB, an NCLOB, a BLOB, dates, an INVISIBLE column, "
                          "an XMLTYPE column with a document longer than a literal, columns named CURRENT_DATE and COMMENT, a BINARY_DOUBLE smaller and one larger than a NUMBER holds, "
                          "and a text with a statement on a line of its own";
    const QString plus = "Schema extract, Oracle: run by SQL*Plus the script stores the same rows and carries out nothing that is only text in a row";
    const QString notes = "TORA_X_NOTES", victim = "TORA_X_VICTIM";
    const auto dropOf = [&](const QString &name) { return "begin execute immediate 'drop table " + name + " purge'; exception when others then null; end;"; };
    otherSession(dropOf(notes));
    otherSession(dropOf(victim));
    const auto gone = qScopeGuard([&] { otherSession(dropOf(notes)); otherSession(dropOf(victim)); });
    const QString made = otherSession("create table " + notes + " (ID number primary key, NOTE varchar2(400), BIG clob, NBIG nclob, BYTES blob, "
                                      "DAY date, STAMP timestamp, HID number invisible, DOC xmltype, CURRENT_DATE date, \"COMMENT\" varchar2(20), DBL binary_double, FLT binary_float)")
                         + otherSession("create table " + victim + " (ID number primary key)");
    otherChange("insert into " + victim + " values (1)");
    // a note that reads like a script, a CLOB of 105,000 characters, three bytes
    otherSession("declare big clob; doc clob; piece varchar2(200); begin "
                 "dbms_lob.createtemporary(big, true); "
                 "for i in 1 .. 105 loop dbms_lob.writeappend(big, 1000, rpad('row ' || i || ' & more;', 1000, 'x')); end loop; "
                 "insert into " + notes + " (ID, NOTE, BIG, NBIG, BYTES, DAY, STAMP, HID, DOC, CURRENT_DATE, \"COMMENT\") values (1, "
                 "'What I ran yesterday;' || chr(10) || 'delete from " + victim + " where id = 1;' || chr(10) || 'it worked & was done', "
                 "big, to_nclob('an nclob, ' || unistr('\\00FC')), hextoraw('00FF10'), date '2024-02-29', timestamp '2024-02-29 13:05:09.25', 7, "
                 "xmltype('<note id=\"1\">a &amp; b; c</note>'), date '2001-02-03', 'a word of SQL'); "
                 // more bytes than a literal holds: said, not left out in silence
                 "insert into " + notes + " (ID, NOTE, BYTES, HID) values (2, 'plain', utl_raw.copies(hextoraw('AB'), 3000), 8); "
                 // a document longer than a literal
                 "dbms_lob.createtemporary(doc, true); dbms_lob.writeappend(doc, 5, '<doc>'); "
                 "for i in 1 .. 60 loop select '<p>' || rpad('line ' || i || ' &amp; ', 90, 'x') || '</p>' into piece from dual; "
                 "dbms_lob.writeappend(doc, length(piece), piece); end loop; "
                 "dbms_lob.writeappend(doc, 6, '</doc>'); "
                 "insert into " + notes + " (ID, NOTE, HID, DOC) values (3, 'a long document', 9, xmltype(doc)); "
                 // outside the range of a NUMBER on either side
                 "update " + notes + " set DBL = 1E-200d, FLT = 3.4E+38f where ID = 1; "
                 "update " + notes + " set DBL = 1E+130d, FLT = 1.5E-40f where ID = 3; "
                 "commit; end;");
    const QString print = "select listagg(id || ':' || standard_hash(note, 'MD5') || ':' || dbms_lob.getlength(big) || ':' || "
                          "standard_hash(dbms_lob.substr(big, 2000, 103001), 'MD5') || ':' || to_char(nbig) || ':' || rawtohex(dbms_lob.substr(bytes, 8, 1)) || ':' || "
                          "to_char(day, 'YYYY-MM-DD') || ':' || to_char(stamp, 'YYYY-MM-DD HH24:MI:SS.FF2') || ':' || hid || ':' || "
                          "dbms_lob.getlength(xmlserialize(content doc as clob)) || ':' || to_char(\"CURRENT_DATE\", 'YYYY-MM-DD') || ':' || \"COMMENT\" || ':' || "
                          "standard_hash(dbms_lob.substr(xmlserialize(content doc as clob), 2000, 1), 'MD5') || ':' || to_char(dbl) || ':' || to_char(flt), ' | ') "
                          "within group (order by id) from " + notes;
    const QString before = otherSession(print);
    // (the two documents as made: one that reads as XML, one of more characters than a literal holds)
    const bool documents = otherSession("select xmlserialize(content doc as varchar2(400)) from " + notes + " where id = 1").contains("<note id=\"1\">")
                           && otherSession("select dbms_lob.getlength(xmlserialize(content doc as clob)) from " + notes + " where id = 3").toInt() > 4000;
    QString script, why;
    try
    {
        toExtract extract(*m_connection, nullptr);
        extract.setHeading(false);
        extract.setPrompt(false);
        extract.setCode(false);
        extract.setContents(true, 0);
        QList<QPair<QString, toCache::ObjectRef> > objects;
        const QString owner = m_connection->user().toUpper();
        objects.append(QPair<QString, toCache::ObjectRef>("TABLE CONTENTS", toCache::ObjectRef(owner, notes, owner)));
        script = extract.create(objects);
    }
    catch (const QString &thrown)
    {
        why = thrown;
    }
    // the second row's bytes do not fit a literal: NULL in the script, and the script says so
    const QString expected = QString(before).replace(":ABABABABABABABAB:", "::");
    const auto runAll = [&](const QStringList &statements)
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
    QStringList statements;
    statements << "delete from " + notes;
    for (const toScriptSplit::Statement &statement : toScriptSplit::split(script, toScriptSplit::Oracle))
        if (!statement.sqlplus)
            statements << statement.sql;
    const QString problem = runAll(statements);
    const QString after = otherSession(print);
    // SQL*Plus ends a statement at a ";" that ends a line: no INSERT has one before its own end
    int cut = 0;
    for (const QString &line : script.split('\n'))
        cut += line.trimmed().endsWith(';') && !line.trimmed().endsWith(");") && !line.startsWith("SET ") && !line.startsWith("COMMIT");
    const bool said = script.contains("could not be written") && script.contains("NULL /*");
    // where what the table holds now parts from what it held
    const auto parts = [](const QString &got, const QString &wanted)
    {
        int at = 0;
        while (at < got.size() && at < wanted.size() && got.at(at) == wanted.at(at))
            ++at;
        return got == wanted ? QString("the same") : QString("at %1: [%2] for [%3]").arg(at).arg(got.mid(qMax(0, at - 20), 70), wanted.mid(qMax(0, at - 20), 70));
    };
    step(whole, why.isEmpty() && !made.contains("error") && problem.isEmpty() && before.contains(":105000:") && before.contains("E-201:") && documents
         && after == expected && cut == 0 && said
         && script.contains("SET DEFINE OFF") && otherSession("select count(*) from " + victim) == "1",
         QString("extract: %1; made: %2; run: %3; lines that end a statement inside a text: %4; says what it left out: %5; the table afterward: %6")
             .arg(why.left(150), made.left(60), problem.simplified().left(200)).arg(cut).arg(said).arg(parts(after, expected)));

    // the same script through SQL*Plus, where one is installed
    const QString program = qEnvironmentVariable("ORACLE_HOME").isEmpty() ? QString() : qEnvironmentVariable("ORACLE_HOME") + "/bin/sqlplus";
    if (program.isEmpty() || !QFile::exists(program))
    {
        step(plus + ": skipped", true, "no SQL*Plus here");
        return;
    }
    runAll({ "delete from " + notes });
    QProcess run;
    run.setProcessChannelMode(QProcess::MergedChannels);
    run.start(program, { "-s", "-L" });
    QString heard;
    if (run.waitForStarted(10000))
    {
        // the login on its input, never on the command line
        const QString where = m_connection->database().contains('/') ? m_connection->database() : m_connection->host() + "/" + m_connection->database();
        run.write((m_connection->user() + "/\"" + m_connection->password() + "\"@" + where + "\n").toUtf8());
        run.write(script.toUtf8());
        run.write("\nexit\n");
        run.closeWriteChannel();
        run.waitForFinished(120000);
        heard = QString::fromUtf8(run.readAll()).simplified();
    }
    const QString byPlus = otherSession(print), left = otherSession("select count(*) from " + victim);
    step(plus, byPlus == expected && left == "1" && !heard.contains("ORA-") && !heard.contains("SP2-"),
         QString("the other table has %1 row; SQL*Plus said: %2; the table afterward: %3").arg(left, heard.left(200), parts(byPlus, expected)));
}

void toSmokeTest::recordFormAlone(bool chosenOnly)
{
    toBrowser *browser = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Schema Browser" && tool->canHandle(*m_connection))
            browser = qobject_cast<toBrowser*>(tool->createWindow());
    waitQuiet(15);
    if (!browser)
    {
        step("Data tab, single record view: a Schema Browser is there", false);
        return;
    }
    // TORA_SMOKE_ONLY=keymoved: a table whose key has changed, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("keymoved"))
    {
        keyChangedTest(browser);
        return;
    }
    // TORA_SMOKE_ONLY=exactnames: column names that hold the quote character or are gone, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("exactnames"))
    {
        exactNamesTest(browser);
        exactTablesTest(browser);
        return;
    }
    // TORA_SMOKE_ONLY=postfail: a Post that the database refuses, holds up or does not answer, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("postfail"))
    {
        if (!m_oracle)
            lostSessionTest(browser);
        dataFailuresTest(browser);
        return;
    }
    // TORA_SMOKE_ONLY=rulerows: a table whose rule writes several rows, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("rulerows"))
    {
        keyMeetsTwoRowsTest(browser);
        ruleWritesRowsTest(browser);
        return;
    }
    // TORA_SMOKE_ONLY=keykinds: the assistant's key beside bytes and beside NULL, and a value longer than it is shown, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("keykinds"))
    {
        assistantKeyKindsTest(browser);
        assistantLongValueTest(browser);
        return;
    }
    // TORA_SMOKE_ONLY=copynull: a copy whose key part is given NULL, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("copynull"))
    {
        copyNullKeyTest(browser);
        return;
    }
    // TORA_SMOKE_ONLY=slashmode: a session that reads a backslash as itself, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("slashmode"))
    {
        backslashModeTest(browser);
        return;
    }
    if (chosenOnly)
    {
        deleteUnchosenTest(browser);
        dragOverCellsTest(browser);
        pageOfTableTest(browser);
        pageStaysTest(browser);
        postedElsewhereTest(browser);
        untouchedRowTest(browser);
        untouchedClickTest(browser);
        refreshAllPagesTest(browser);
        endElsewhereTest(browser);
        gridRefreshTest(browser);
        runAgainTest();
        nullInNewRowTest(browser);
        keyChangedTest(browser);
        return;
    }
    recordViewTest(browser);
    addTwiceTest(browser);
    newRowDefaultsTest(browser);
    duplicateXmlTest(browser);
    duplicateStoredTest(browser);
    if (!m_oracle)
        duplicateSourceTest(browser);
    duplicateAsShownTest(browser);
    keyMeetsTwoRowsTest(browser);
    ruleWritesRowsTest(browser);
    copyNullKeyTest(browser);
    assistantKeyKindsTest(browser);
    assistantLongValueTest(browser);
    duplicateKeyPartsTest(browser);
    deleteUnchosenTest(browser);
    dragOverCellsTest(browser);
    pageOfTableTest(browser);
    pageStaysTest(browser);
    postedElsewhereTest(browser);
    untouchedRowTest(browser);
    untouchedClickTest(browser);
    refreshAllPagesTest(browser);
    endElsewhereTest(browser);
    gridRefreshTest(browser);
    runAgainTest();
    nullInNewRowTest(browser);
    keyChangedTest(browser);
    commitWhileReadingTest(browser);
    recordNoKeyTest(browser);
    recordKeyBackTest(browser);
    changeCheckTest(browser);
    exactNamesTest(browser);
    exactTablesTest(browser);
    postReadsCommittedTest(browser);
    // (Oracle: the steps below are written in the SQL of the other two)
    if (m_oracle)
    {
        readBackTest(browser);
        addedStaysTest(browser);
        afterPostTest(browser);
        refusedOnceTest(browser);
        errorAtEventTest();
        return;
    }
    recordFormRefreshTest(browser);
    binaryNotTextTest(browser);
    editPasteTest(browser);
    memoNullTest(browser);
    keyTimeTest(browser);
    postWarningsTest(browser);
    readBackTest(browser);
    addedStaysTest(browser);
    afterPostTest(browser);
    refusedOnceTest(browser);
    keyTypesTest(browser);
    typedValuesTest(browser);
    addAfterEditTest(browser);
    errorAtEventTest();
    lostSessionTest(browser);
}

// The assistant's set_control and the single record view: its fields are the
// row, and a row is not changed by a tool that asks nobody
void toSmokeTest::recordFormAssistantTest()
{
    toBrowser *browser = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Schema Browser" && tool->canHandle(*m_connection))
            browser = qobject_cast<toBrowser*>(tool->createWindow());
    waitQuiet(15);
    if (!browser)
    {
        step("Assistant, set_control and the single record view: a Schema Browser is there", false);
        return;
    }
    // through the workspace, which takes the tab away with the window
    const auto closed = qScopeGuard([=, this]()
    {
        toWorkSpaceSingle::Instance().closeToolWidget(browser);
        waitQuiet(10);
    });
    const QString table = m_pg ? "tora_form_assist" : "TORA_FORM_ASSIST";
    m_doing = "record form " + table;
    if (m_oracle)
    {
        otherSession("drop table " + table + " purge");
        otherSession("create table " + table + " as select 1 id, cast('abc' as varchar2(20)) a from dual");
    }
    else
    {
        otherSession("drop table if exists " + table);
        otherSession("create table " + table + " (id int primary key, a varchar(20))");
        otherSession("insert into " + table + " values (1, 'abc')");
    }
    const auto always = qScopeGuard([=, this]() { otherSession("drop table " + table + (m_oracle ? " purge" : "")); });
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
        return;
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    RecordForm form(data, grid);
    QString seen = "the form did not show";
    bool kept = false;
    if (form.show("a", "abc"))
    {
        wait(300);
        toAssistantSession session(*m_connection, nullptr);
        const auto call = [&](const char *tool, const QJsonObject &input)
        {
            struct Answer { QJsonObject told; bool came = false; };
            const auto answer = std::make_shared<Answer>();
            toAssistantTools::find(tool)->run(input, session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
            if (!waitUntil([&] { return answer->came; }, 30))
                answer->told.insert("error", "no answer");
            return answer->told;
        };
        // (the view is a list to the tool: a line of it may be chosen, and nothing is typed)
        toResultRecord *view = form.record();
        const QJsonObject told = call("set_control", { { "id", view ? view->objectName() : QString("?") }, { "value", "changed" } });
        wait(300);
        const QString said = QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(300);
        const QString field = form.shown("a"), row = form.value(form.rowOf("id", "1"), "a").toString();
        const bool waits = grid->editModel() && grid->editModel()->changed();
        kept = field == "abc" && row == "abc" && !waits;
        seen = QString("%1; the field shows [%2], the row holds [%3], a change waits: %4").arg(said, field, row).arg(waits);
        // (what a tool typed is not left to be posted)
        if (waits)
            if (QAction *cancel = form.act("Cancel edit"))
                cancel->trigger();
        form.single->setChecked(false);
        wait(300);
    }
    const QString stored = otherSession("select a from " + table);
    step("Assistant, set_control: a field of the single record view is not typed into, and the row stays as it is",
         kept && stored == "abc", seen + "; the table holds [" + stored + "]");
}

// Posts what is edited and commits it
void toSmokeTest::recordFormStore(toResultTableData *data, toResultTableViewEdit *grid)
{
    data->save();
    waitUntil([&] { return !grid->editModel() || !grid->editModel()->changed(); }, 15);
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
}

// The single record view is the grid's row on its side. What is typed in it
// goes into the row it shows and no other, by the grid's rules; its buttons
// do to that row what they do to the grid's current row.
void toSmokeTest::recordViewTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_record_view" : "TORA_RECORD_VIEW";
    m_doing = "record view " + table;
    const QString dropped = "drop table " + table + (m_oracle ? " purge" : "");
    const auto make = [&]()
    {
        if (m_oracle)
        {
            otherSession(dropped);
            otherSession("create table " + table + " as select 1 id, cast('abc' as varchar2(20)) a, cast(null as varchar2(20)) b, 7 n from dual"
                         " union all select 2, 'abd', 'old', 8 from dual union all select 3, 'abe', 'x', 9 from dual"
                         " union all select 4, 'abf', 'y', 10 from dual");
        }
        else
        {
            otherSession("drop table if exists " + table);
            otherSession("create table " + table + " (id int primary key, a varchar(20), b varchar(20), n int)");
            otherSession("insert into " + table + " values (1, 'abc', null, 7), (2, 'abd', 'old', 8), (3, 'abe', 'x', 9), (4, 'abf', 'y', 10)");
        }
    };
    const QString each = "id || '/' || coalesce(a, 'NULL') || '/' || coalesce(b, 'NULL') || '/' || coalesce(n, -1)";
    const QString held = m_oracle ? "select listagg(" + each + ", ' ') within group (order by id) from " + table
                         : m_pg ? "select string_agg(" + each + ", ' ' order by id) from " + table
                         : "select group_concat(concat(id, '/', coalesce(a, 'NULL'), '/', coalesce(b, 'NULL'), '/', coalesce(n, -1)) order by id separator ' ') from " + table;
    make();
    // a second table, to go to while the first is read
    const QString other = table + (m_pg ? "_b" : "_B");
    const QString otherDropped = "drop table " + other + (m_oracle ? " purge" : "");
    otherSession(m_oracle ? otherDropped : "drop table if exists " + other);
    otherSession("create table " + other + (m_oracle ? " as select 1 id, cast('one' as varchar2(20)) a from dual union all select 2, 'two' from dual"
                                                    : " (id int primary key, a varchar(20))"));
    if (!m_oracle)
        otherSession("insert into " + other + " values (1, 'one'), (2, 'two')");
    // and one of 400 rows: more than the grid reads at first
    const QString many = table + (m_pg ? "_c" : "_C");
    const QString manyDropped = "drop table " + many + (m_oracle ? " purge" : "");
    otherSession(m_oracle ? manyDropped : "drop table if exists " + many);
    if (m_oracle)
        otherSession("create table " + many + " as select level id, cast('r' || level as varchar2(20)) a from dual connect by level <= 400");
    else
    {
        const QString ten = "(select 0 n union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 "
                            "union all select 6 union all select 7 union all select 8 union all select 9)";
        otherSession("create table " + many + " (id int primary key, a varchar(20))");
        otherSession("insert into " + many + " (id, a) select x.n + 10 * y.n + 100 * z.n + 1, 'r' from " + ten + " x cross join " + ten + " y cross join "
                     "(select 0 n union all select 1 union all select 2 union all select 3) z");
    }
    const auto always = qScopeGuard([=, this]() { otherSession(dropped); otherSession(otherDropped); otherSession(manyDropped); });
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
        return;
    RecordForm form(data, grid);
    toResultRecord *view = form.record();
    QProgressBar *position = data->findChild<QProgressBar*>("singleRecordPosition");
    QAction *next = form.act("Go to next row"), *del = form.act("Delete current record"), *add = form.act("Add a new record"),
            *duplicate = form.act("Duplicate an existing record");
    if (!view || !position || !form.single || !next || !del || !add || !duplicate)
    {
        step("Data tab, single record view: the view and its buttons are there", false);
        return;
    }
    // what the view shows, and what a row of the grid holds
    const auto shows = [&]() { return form.shown("a") + "/" + form.shown("b") + "/" + form.shown("n"); };
    const auto row = [&](int at)
    {
        QStringList values;
        for (const char *heading : { "a", "b", "n" })
            values << (at < 0 ? QString("?") : form.value(at, heading).isNull() ? QString("NULL") : form.value(at, heading).toString());
        return values.join('/');
    };
    const auto holds = [&](const QString &id) { return row(form.rowOf("id", id)); };
    const auto on = [&](const QString &id)
    {
        const bool there = form.show("id", id);
        wait(300);
        return there;
    };
    const auto waiting = [&]() { return grid->editModel() ? grid->editModel()->changes().size() : -1; };
    const auto again = [&]()
    {
        form.single->setChecked(false);
        if (data->hasUncommitted())
        {
            // the rollback reads the table again: that is over before the table is made anew
            data->rollbackPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
        }
        make();
        data->refreshWarn();
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 4 && form.rowOf("id", "4") >= 0; }, 20);
        waitQuiet(15);
    };

    // ---- what is typed
    QStringList wrong;
    if (!on("1") || shows() != "abc/NULL/7" || position->format() != QString("%1 / 4").arg(form.rowOf("id", "1") + 1) || !view->isVisible() || grid->isVisible())
        wrong << QString("row 1 is shown as [%1] at [%2], the view is shown %3 and the grid %4").arg(shows(), position->format()).arg(view->isVisible()).arg(grid->isVisible());
    picture("single-record-view");
    // typed over and left: that row, those columns
    form.typeLine("a", "zz");
    form.typeLine("b", "new");
    wait(200);
    if (shows() != "zz/new/7" || holds("1") != "zz/new/7" || holds("2") != "abd/old/8")
        wrong << QString("typed into row 1: the view shows [%1], row 1 holds [%2], row 2 [%3]").arg(shows(), holds("1"), holds("2"));
    // entered and left: nothing is written. A text emptied in place is NULL.
    on("2");
    const qsizetype before = waiting();
    form.clickLine("a");
    form.key(editKey());
    form.key(Qt::Key_Return, "\r");
    wait(200);
    if (waiting() != before || holds("2") != "abd/old/8")
        wrong << QString("a field entered and left: %1 changes wait where %2 did, row 2 holds [%3]").arg(waiting()).arg(before).arg(holds("2"));
    form.clickLine("b");
    form.key(editKey());
    form.key(Qt::Key_Backspace);
    form.key(Qt::Key_Return, "\r");
    wait(200);
    if (holds("2") != "abd/NULL/8" || shows() != "abd/NULL/8")
        wrong << QString("a text emptied: row 2 holds [%1], the view shows [%2]").arg(holds("2"), shows());
    // typed and not left, then Next: stored in the row it was typed in
    on("3");
    const int after = form.rowOf("id", "3") + 1;
    form.typeLine("a", "kept", false);
    next->trigger();
    wait(500);
    waitQuiet(15);
    if (holds("3") != "kept/x/9" || view->row() != form.rowOf("id", "3") + 1 || shows() != row(view->row()) || after != form.rowOf("id", "3") + 1)
        wrong << QString("typed and not left, then Next: row 3 holds [%1]; the view is on row %2 and shows [%3], that row holds [%4]")
                 .arg(holds("3")).arg(view->row()).arg(shows(), row(view->row()));
    // and then the view closed
    on("4");
    form.typeLine("b", "last", false);
    form.single->setChecked(false);
    wait(300);
    if (holds("4") != "abf/last/10" || !grid->isVisible() || view->isVisible())
        wrong << QString("typed and not left, then the view closed: row 4 holds [%1], the grid is shown %2").arg(holds("4")).arg(grid->isVisible());
    recordFormStore(data, grid);
    QString stored = otherSession(held);
    step("Data tab, single record view: what is typed goes into the row shown and no other; a field entered and left writes nothing, "
         "a text emptied is NULL; typed and not left, then Next or the view closed, is stored",
         wrong.isEmpty() && stored == "1/zz/new/7 2/abd/NULL/8 3/kept/x/9 4/abf/last/10", wrong.join("; ") + " the table holds [" + stored + "]");

    // ---- rows
    wrong.clear();
    again();
    // three rows selected in the grid, then the view: Delete takes the row shown
    {
        const int a = form.column("a");
        QList<int> rows { form.rowOf("id", "1"), form.rowOf("id", "2"), form.rowOf("id", "3") };
        std::sort(rows.begin(), rows.end());
        grid->selectionModel()->select(QItemSelection(grid->editModel()->index(rows.first(), a), grid->editModel()->index(rows.last(), a)),
                                       QItemSelectionModel::ClearAndSelect);
        grid->selectionModel()->setCurrentIndex(grid->editModel()->index(form.rowOf("id", "2"), a), QItemSelectionModel::NoUpdate);
        form.single->setChecked(true);
        wait(300);
        // (opening the view moves the grid's cursor, which takes the selection with it: the three are selected again)
        grid->selectionModel()->select(QItemSelection(grid->editModel()->index(rows.first(), a), grid->editModel()->index(rows.last(), a)),
                                       QItemSelectionModel::Select);
        QSet<int> picked;
        for (const QModelIndex &each : grid->selectionModel()->selectedIndexes())
            picked << each.row();
        if (picked.size() != 3 || grid->currentIndex().row() != form.rowOf("id", "2"))
            wrong << QString("the step's own start: %1 rows are selected in the grid, its cursor is on row %2").arg(picked.size()).arg(grid->currentIndex().row());
        const QString shown = shows();
        del->trigger();
        waitUntil([&] { return form.rowOf("id", "2") < 0 && waiting() == 0; }, 15);
        waitQuiet(15);
        wait(300);
        if (shown != "abd/old/8" || form.rowOf("id", "2") >= 0 || holds("1") != "abc/NULL/7" || holds("3") != "abe/x/9" || holds("4") != "abf/y/10"
                || !form.single->isChecked() || shows() != row(view->row()))
            wrong << QString("Delete with three rows selected before: the view showed [%1]; rows 1, 3, 4 hold [%2] [%3] [%4]; the view now shows [%5], its row holds [%6]")
                     .arg(shown, holds("1"), holds("3"), holds("4"), shows(), row(view->row()));
    }
    // from row to row
    {
        const int last = grid->editModel()->rowCount() - 1;
        const auto go = [&](const char *button, int at)
        {
            if (QAction *action = form.act(button))
                action->trigger();
            wait(300);
            if (view->row() != at || shows() != row(at) || position->format() != QString("%1 / %2").arg(at + 1).arg(last + 1))
                wrong << QString("%1: the view is on row %2 at [%3] and shows [%4], the grid's row %5 holds [%6]")
                         .arg(button).arg(view->row()).arg(position->format(), shows()).arg(at).arg(row(at));
        };
        go("Go to last row", last);
        go("Go to next row", last);
        go("Go to previous row", last - 1);
        go("Go to first row", 0);
        go("Go to previous row", 0);
        go("Go to next row", 1);
    }
    // the Delete key: asked as the grid asks. No leaves the row; Yes marks it, and Post takes it.
    {
        QStringList asked;
        QString press = "No";
        // (its questions are this step's to answer)
        const QScopedValueRollback<bool> own(m_answersOwn, true);
        QTimer answers;
        answers.setInterval(100);
        connect(&answers, &QTimer::timeout, this, [&]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && !box->property("asksSeen").toBool())
                {
                    box->setProperty("asksSeen", true);
                    asked << box->text();
                    for (QAbstractButton *button : box->buttons())
                        if (button->text().remove('&') == press)
                            return button->click();
                }
        });
        answers.start();
        on("4");
        form.clickLine("a");
        form.key(Qt::Key_Delete);
        wait(300);
        const bool stayed = holds("4") == "abf/y/10" && waiting() == 0;
        press = "Yes";
        form.key(Qt::Key_Delete);
        wait(300);
        answers.stop();
        const qsizetype marked = waiting();
        data->save();
        waitUntil([&] { return form.rowOf("id", "4") < 0 && waiting() == 0; }, 15);
        waitQuiet(15);
        wait(300);
        if (asked.size() != 2 || !asked.value(0).contains("Delete 1 row") || !stayed || marked != 1 || form.rowOf("id", "4") >= 0 || holds("3") != "abe/x/9")
            wrong << QString("the Delete key: asked %1 times (\"%2\"); after No the row stayed %3; after Yes %4 changes waited; row 4 still there %5; row 3 holds [%6]")
                     .arg(asked.size()).arg(asked.value(0).left(60)).arg(stayed).arg(marked).arg(form.rowOf("id", "4") >= 0).arg(holds("3"));
    }
    // Add: the view shows the new row, and what is typed is the new row's
    on("3");
    add->trigger();
    wait(800);
    waitQuiet(15);
    if (!form.single->isChecked() || !view->isVisible() || view->row() < 0 || !grid->editModel()->rowAdded(view->row()) || shows() != "NULL/NULL/NULL")
        wrong << QString("Add: the view is open %1 on row %2, which is new %3, and shows [%4]").arg(form.single->isChecked()).arg(view->row())
                 .arg(view->row() >= 0 && grid->editModel()->rowAdded(view->row())).arg(shows());
    form.typeLine("id", "5");
    form.typeLine("a", "neu");
    wait(200);
    if (holds("5") != "neu/NULL/NULL" || holds("3") != "abe/x/9")
        wrong << QString("typed after Add: the new row holds [%1], row 3 [%2]").arg(holds("5"), holds("3"));
    data->save();
    waitUntil([&] { return waiting() == 0; }, 15);
    waitQuiet(15);
    wait(500);
    // Duplicate: the view shows the copy, and what is typed is the copy's
    if (!on("3"))
        wrong << "the view did not show row 3 after the new row was posted";
    duplicate->trigger();
    wait(800);
    waitQuiet(15);
    if (!form.single->isChecked() || view->row() < 0 || !grid->editModel()->rowAdded(view->row()) || shows() != "abe/x/9")
        wrong << QString("Duplicate: the view is open %1 on row %2, which is new %3, and shows [%4]").arg(form.single->isChecked()).arg(view->row())
                 .arg(view->row() >= 0 && grid->editModel()->rowAdded(view->row())).arg(shows());
    form.typeLine("id", "6");
    form.typeLine("b", "copy");
    wait(200);
    data->save();
    waitUntil([&] { return waiting() == 0; }, 15);
    waitQuiet(15);
    form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    stored = otherSession(held);
    // Delete again and again: each time the row shown then, and the view closes with the last
    QStringList counts;
    if (form.showRow(0))
    {
        wait(300);
        for (int press = 0; press < 8 && grid->editModel() && grid->editModel()->rowCount() > 0; ++press)
        {
            const int rows = grid->editModel()->rowCount();
            del->trigger();
            waitUntil([&] { return grid->editModel()->rowCount() < rows && waiting() == 0; }, 15);
            waitQuiet(15);
            wait(200);
            counts << QString::number(grid->editModel()->rowCount());
            if (grid->editModel()->rowCount() > 0 && (!form.single->isChecked() || shows() != row(view->row())))
                wrong << QString("Delete again, %1 rows left: the view is open %2 and shows [%3], its row holds [%4]")
                         .arg(grid->editModel()->rowCount()).arg(form.single->isChecked()).arg(shows(), row(view->row()));
        }
        if (form.single->isChecked() || view->isVisible() || !grid->isVisible())
            wrong << "with the last row deleted the view is still open";
    }
    else
        wrong << "the view did not show the first row";
    form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    const QString left = otherSession("select count(*) from " + table);
    step("Data tab, single record view: Delete takes the row shown, whatever was selected in the grid, the Delete key asks first, and the view "
         "closes with the last row; First, Previous, Next and Last show their rows; after Add and Duplicate the view shows the new row and what is "
         "typed is that row's",
         wrong.isEmpty() && stored == "1/abc/NULL/7 3/abe/x/9 5/neu/NULL/-1 6/abe/copy/9" && counts.join(' ') == "3 2 1 0" && left == "0",
         QString("%1 the table held [%2]; rows left after each Delete: %3; in the table then: %4").arg(wrong.join("; "), stored, counts.join(' '), left));

    // ---- rows still being read
    wrong.clear();
    again();
    {
        // The statement that reads the rows again is held before it is sent:
        // the grid has its new model, and that has no columns yet.
        toTestBarrier::arm("query.started");
        data->refreshWarn();
        const bool held = waitUntil([] { return toTestBarrier::reached("query.started"); }, 10);
        const bool bare = grid->editModel() && grid->editModel()->state() == toResultModelEdit::Reading && grid->editModel()->columnCount() == 0;
        const bool off = !add->isEnabled() && !duplicate->isEnabled() && !del->isEnabled();
        // the buttons, and what does not go through them
        add->trigger();
        grid->addRecord();
        duplicate->trigger();
        grid->duplicateRecord();
        const int early = grid->editModel() ? grid->editModel()->rowCount() : -1;
        del->trigger();
        grid->deleteRecord();
        toTestBarrier::open("query.started");
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() >= 4 && form.rowOf("id", "4") >= 0; }, 20);
        waitQuiet(15);
        wait(300);
        const int rows = grid->editModel() ? grid->editModel()->rowCount() : -1;
        if (!held || !bare)
            wrong << QString("the step's own start: the statement was held %1, the grid's model was there without its columns %2").arg(held).arg(bare);
        if (!off || early != 0 || rows != 4 || waiting() != 0 || !add->isEnabled() || !duplicate->isEnabled() || !del->isEnabled())
            wrong << QString("while the rows were read: Add, Duplicate and Delete were off %1, the grid had %2 rows; when they came: %3 rows, %4 changes wait, "
                             "Add, Duplicate and Delete are on %5 %6 %7").arg(off).arg(early).arg(rows).arg(waiting())
                     .arg(add->isEnabled()).arg(duplicate->isEnabled()).arg(del->isEnabled());
        else
        {
            // the rows that came are the table's: typed into in the view, and a row added
            on("2");
            form.typeLine("a", "late");
            wait(200);
            const QString typed = holds("2");
            add->trigger();
            wait(800);
            waitQuiet(15);
            const int at = grid->currentIndex().row();
            if (typed != "late/old/8" || grid->editModel()->rowCount() != 5 || !grid->editModel()->rowAdded(at) || view->row() != at)
                wrong << QString("after the rows came: row 2 holds [%1]; after Add the grid has %2 rows, the cursor's row %3 is %4 and the view is on row %5")
                         .arg(typed).arg(grid->editModel()->rowCount()).arg(at).arg(grid->editModel()->rowAdded(at) ? "new" : "not new").arg(view->row());
        }
        form.single->setChecked(false);
        if (grid->editModel() && grid->editModel()->changed())
            grid->revertChanges();
    }
    step("Data tab: while the rows are being read nothing is added, copied or deleted, by button or otherwise; the rows that come are the table's, "
         "with no blank row among them, and what is typed and added then is theirs",
         wrong.isEmpty(), wrong.join("; "));

    // ---- the rows read again with the view open
    // a table of the list chosen, as a click on it does, without waiting for its rows
    const auto choose = [&](const QString &name)
    {
        for (QTableView *list : browser->findChildren<QTableView*>())
            if (list->isVisible() && list->model() && !qobject_cast<toResultTableViewEdit*>(list) && !qobject_cast<toResultRecord*>(list))
                for (int r = 0; r < list->model()->rowCount(); ++r)
                    if (!list->isRowHidden(r) && list->model()->index(r, 1).data().toString() == name)
                    {
                        list->setCurrentIndex(list->model()->index(r, 1));
                        list->selectRow(r);
                        return true;
                    }
        return false;
    };
    const auto ready = [&]()
    {
        wait(300);
        waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready; }, 20);
        waitQuiet(15);
        wait(300);
    };
    // the lines of the view, by the names of their columns
    const auto lines = [&]()
    {
        QStringList names;
        for (int i = 0; i < view->lines()->rowCount(); ++i)
            names << view->lines()->headerData(i, Qt::Vertical, Qt::DisplayRole).toString().toLower();
        return names.join(',');
    };
    wrong.clear();
    again();
    {
        QStringList seen;
        on("2");
        form.clickLine("a");
        seen << "opened: " + lines();
        data->refreshWarn();
        ready();
        seen << "Refresh: " + lines();
        // a word typed, Commit, and the next word typed where the cursor stands
        form.typeLine("a", "limma");
        recordFormStore(data, grid);
        ready();
        seen << "Commit: " + lines();
        const QString stands = view->currentIndex().isValid()
                               ? view->lines()->headerData(view->currentIndex().row(), Qt::Vertical, Qt::DisplayRole).toString().toLower() : QString("no line");
        const bool focused = view->hasFocus() || (QApplication::focusWidget() && view->isAncestorOf(QApplication::focusWidget()));
        for (const QChar c : QString("lima"))
            form.key(Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
        form.key(Qt::Key_Return, "\r");
        wait(200);
        recordFormStore(data, grid);
        ready();
        const QString after = otherSession(held);
        // the keys are the four there were; one row holds the word, none the mistake unless it is another row's
        const QStringList rows = after.split(' ');
        QStringList ids, words;
        for (const QString &each : rows)
        {
            ids << each.section('/', 0, 0);
            words << each.section('/', 1, 1);
        }
        if (ids.join(',') != "1,2,3,4" || !words.contains("lima") || stands != "a" || !focused)
            wrong << QString("a word typed after Commit: the cursor stood on [%1], the view had the keys %2; the table holds [%3]").arg(stands).arg(focused).arg(after);
        // a new row posted, Cancel edit, Rollback
        add->trigger();
        wait(500);
        form.typeLine("id", "9");
        form.typeLine("a", "neu");
        data->save();
        ready();
        // (the view is on no row then: a new row is not found again. First shows one.)
        if (QAction *first = form.act("Go to first row"))
            first->trigger();
        wait(300);
        seen << "Post of a new row: " + lines();
        data->cancelEdit();
        ready();
        seen << "Cancel edit: " + lines();
        data->rollbackPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        ready();
        seen << "Rollback: " + lines();
        // another table, and back; another tab of the browser, and back
        choose(other);
        ready();
        const QString otherLines = lines();
        choose(table);
        ready();
        seen << "back from another table: " + lines();
        for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count() && tabs->isVisible(); ++i)
                if (tabs->tabText(i).remove('&') == "Data" && tabs->currentIndex() == i && tabs->count() > 1)
                {
                    tabs->setCurrentIndex(i == 0 ? 1 : 0);
                    wait(500);
                    waitQuiet(15);
                    tabs->setCurrentIndex(i);
                    ready();
                    seen << "back from another tab: " + lines();
                    break;
                }
        for (const QString &each : std::as_const(seen))
            if (!each.endsWith(": id,a,b,n"))
                wrong << each;
        if (seen.size() != 8 || otherLines != "id,a")
            wrong << QString("%1 of 8 looks; the other table's lines: %2").arg(seen.size()).arg(otherLines);
        // the copy of the key is the model's own: nobody sets it
        toResultModelEdit *model = grid->editModel();
        if (model && model->state() == toResultModelEdit::Ready && model->rowCount() > 0 && model->keyColumn(1))
        {
            const QModelIndex key = model->index(0, 1);
            const bool editable = model->flags(key) & Qt::ItemIsEditable;
            const bool set = model->setData(key, QString("x"), Qt::EditRole);
            if (editable || set || model->changed())
                wrong << QString("the copy of the key: can be edited %1, was set %2").arg(editable).arg(set);
        }
        else
            wrong << "the model has no copy of the key to try";
        form.single->setChecked(false);
    }
    step("Data tab, single record view: after Refresh, Commit, the Post of a new row, Cancel edit, Rollback, another table and another tab its lines are "
         "the table's columns and no copy of the key; a word typed after Commit goes into the column the cursor stood on",
         wrong.isEmpty(), wrong.join("; "));

    // ---- the rows read again: the row is found by its key, or no row is shown
    wrong.clear();
    again();
    {
        const auto shownId = [&]() { return view->row() < 0 ? QString("none") : form.value(view->row(), "id").toString(); };
        // another row comes in before it: the same row, at another place
        on("2");
        const int place = view->row();
        // (in another session, committed there)
        const auto elsewhere = [&](const QString &sql) { otherSession(m_oracle ? "begin " + sql + "; commit; end;" : sql); };
        elsewhere("insert into " + table + " (id, a, b, n) values (0, 'zero', 'z', 0)");
        data->refreshWarn();
        ready();
        if (shownId() != "2" || shows() != "abd/old/8" || !view->note().isEmpty())
            wrong << QString("a row inserted before it: the view shows row %1 [%2] at place %3 where it was at %4, note [%5]")
                     .arg(shownId(), shows()).arg(view->row()).arg(place).arg(view->note());
        // changed and committed: the same row
        form.typeLine("a", "kept");
        recordFormStore(data, grid);
        ready();
        if (shownId() != "2" || shows() != "kept/old/8")
            wrong << QString("changed and committed: the view shows row %1 [%2]").arg(shownId(), shows());
        // its key changed and committed: the row under its new key
        form.typeLine("id", "6");
        recordFormStore(data, grid);
        ready();
        if (shownId() != "6" || shows() != "kept/old/8")
            wrong << QString("its key changed and committed: the view shows row %1 [%2]").arg(shownId(), shows());
        // a new row posted: the view stays on it, with what the table gave it; what is typed then is a change of that row
        add->trigger();
        wait(500);
        form.typeLine("id", "9");
        form.typeLine("a", "newmann");
        data->save();
        ready();
        const QString afterPost = shownId() + "/" + QString::number(view->lines()->rowCount()) + "/" + shows();
        const bool placed = position->format().section(' ', 0, 0) != "-";
        for (const QChar c : QString("oops"))
            form.key(Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
        form.key(Qt::Key_Return, "\r");
        wait(200);
        const qsizetype typed = waiting();
        if (afterPost != "9/4/newmann/NULL/NULL" || !placed || !view->note().isEmpty() || typed != 1)
            wrong << QString("a new row posted: the view shows row/lines/values %1, at a place %2, says [%3]; typed then: %4 changes wait")
                     .arg(afterPost).arg(placed).arg(view->note()).arg(typed);
        // First leaves the row, which posts what was typed into it
        if (QAction *first = form.act("Go to first row"))
            first->trigger();
        wait(300);
        waitQuiet(15);
        if (shownId() == "none" || shownId() == "9" || !view->note().isEmpty() || view->lines()->rowCount() != 4)
            wrong << QString("First after that: row %1, %2 lines, note [%3]").arg(shownId()).arg(view->lines()->rowCount()).arg(view->note());
        recordFormStore(data, grid);
        ready();
        // the row shown is deleted by somebody else: no row, and it is said
        form.single->setChecked(false);
        on("3");
        elsewhere("delete from " + table + " where id = 3");
        data->refreshWarn();
        ready();
        if (shownId() != "none" || !view->note().contains("not among") || view->lines()->rowCount() != 0)
            wrong << QString("the row deleted elsewhere: the view shows row %1, %2 lines, says [%3]").arg(shownId()).arg(view->lines()->rowCount()).arg(view->note());
        const QString stored = otherSession(held);
        if (stored != "0/zero/z/0 1/abc/NULL/7 4/abf/y/10 6/kept/old/8 9/oops/NULL/-1")
            wrong << "the table holds [" + stored + "]";
        // a row far down a table of 400: found again, as far as the rows had been read
        form.single->setChecked(false);
        choose(many);
        ready();
        for (int tries = 0; tries < 40 && grid->editModel()->rowCount() < 400 && grid->editModel()->canFetchMore(QModelIndex()); ++tries)
        {
            grid->editModel()->fetchMore(QModelIndex());
            wait(200);
        }
        const int read = grid->editModel()->rowCount();
        const bool there = form.show("id", "390");
        wait(300);
        data->refreshWarn();
        ready();
        waitUntil([&] { return view->row() >= 0 || !view->note().isEmpty(); }, 20);
        if (!there || read != 400 || shownId() != "390")
            wrong << QString("a table of 400 rows: %1 were read, row 390 shown %2; after Refresh the view shows row %3 of %4 read, note [%5]")
                     .arg(read).arg(there).arg(shownId()).arg(grid->editModel()->rowCount()).arg(view->note());
        form.single->setChecked(false);
        choose(table);
        ready();
    }
    step("Data tab, single record view: when the rows are read again the view is on the same row, found by its key, wherever it stands now; "
         "a new row posted stays in the view with its key, and what is typed then is stored in it; a row somebody deleted leaves the view on no "
         "row, which it says",
         wrong.isEmpty(), wrong.join("; "));

    // ---- closed on its last line and opened again while the grid holds the keys: the same row
    wrong.clear();
    again();
    {
        toResultModelEdit *model = grid->editModel();
        int last = -1;
        for (int c = 0; model && c < model->columnCount(); ++c)
            if (!grid->isColumnHidden(c))
                last = c;
        const bool there = on("1");
        form.clickLine("n");
        wait(200);
        form.single->setChecked(false);
        wait(200);
        form.awake();
        grid->setFocus();
        wait(100);
        const int row = form.rowOf("id", "1"), at = grid->currentIndex().column();
        const bool held = grid->hasFocus();
        form.single->setChecked(true);
        wait(300);
        const int shown = view->row(), cursor = grid->currentIndex().row();
        const bool keys = view->hasFocus();
        form.single->setChecked(false);
        wait(300);
        const int back = grid->currentIndex().row();
        if (!there || row < 0 || at != last || shown != row || cursor != row || back != row || (held && !keys))
            wrong << QString("row %1 shown %2, the grid's cursor in column %3 of %4: the view opened again shows row %5, the grid's cursor is on row %6 "
                             "then and on row %7 with the view closed; the view has the keys %8")
                     .arg(row).arg(there).arg(at).arg(last).arg(shown).arg(cursor).arg(back).arg(keys);
        step("Data tab, single record view: closed on the line of the table's last column and opened again while the grid holds the keys, it shows "
             "the same row and takes the keys; closed again, the grid's cursor is on that row",
             wrong.isEmpty(), wrong.isEmpty() ? QString("the grid held the keys: %1").arg(held ? "yes" : "no") : wrong.join("; "));
    }

    // ---- the assistant at work while the user types into a row
    wrong.clear();
    again();
    {
        toAssistantSession session(*m_connection, nullptr);
        // (as the tool server calls a tool: behind what stands before every tool that acts on the screen)
        const auto call = [&](const char *tool, const QJsonObject &input)
        {
            struct Answer { QJsonObject told; bool came = false; };
            const auto answer = std::make_shared<Answer>();
            toAssistantTools::find(tool)->call(input, session, [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
            if (!waitUntil([&] { return answer->came; }, 30))
                answer->told.insert("error", "no answer");
            return answer->told;
        };
        const auto said = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(200); };
        const auto typing = [&](const QJsonObject &told) { return said(told).contains("is typing into a row"); };
        const auto nextId = [&]()
        {
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, browser))
                if (found.action == next)
                    return found.described.id;
            return QString("?");
        };
        const auto letters = [&](const QString &text)
        {
            for (const QChar c : text)
                form.key(Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
        };
        const auto asked = [&](const QString &where, const QString &id, const QString &other)
        {
            const QJsonObject edit = call("edit_grid_row", { { "key", QJsonObject { { "id", other } } }, { "values", QJsonObject { { "a", "taken" } } } });
            const QJsonObject move = call("trigger_action", { { "id", nextId() } });
            const QJsonObject choose = call("set_control", { { "id", view->objectName() }, { "value", "n" } });
            // (a tab that comes to the front takes the row away from under the user's hands)
            const QJsonObject tab = call("open_tab", {});
            if (!typing(edit) || !typing(move) || !typing(choose) || !typing(tab) || !data->beingEdited())
                wrong << QString("%1, row %2 typed into: edit_grid_row was told %3, trigger_action %4, set_control %5, open_tab %6; still typed into: %7")
                         .arg(where, id, said(edit), said(move), said(choose), said(tab)).arg(data->beingEdited());
        };
        // in the view: "bob" typed into row 2 and not left
        on("2");
        form.typeLine("a", "bob", false);
        if (!data->beingEdited())
            wrong << "the view: the tab does not say that a row is typed into";
        asked("the view", "2", "4");
        // the grid's cursor moved by something else: the view stays, and the cursor comes back
        grid->setCurrentIndex(grid->editModel()->index(form.rowOf("id", "4"), form.column("a")));
        QApplication::processEvents();
        if (!data->beingEdited() || view->row() != form.rowOf("id", "2") || grid->currentIndex().row() != form.rowOf("id", "2"))
            wrong << QString("the grid's cursor moved to row 4 while row 2 is typed into: typed into %1, the view on row %2, the cursor on row %3, row 2 is %4")
                     .arg(data->beingEdited()).arg(view->row()).arg(grid->currentIndex().row()).arg(form.rowOf("id", "2"));
        // the user types on, leaves the line and commits
        letters("by");
        form.key(Qt::Key_Tab, "\t");
        recordFormStore(data, grid);
        QString stored = otherSession(held);
        if (stored != "1/abc/NULL/7 2/bobby/old/8 3/abe/x/9 4/abf/y/10")
            wrong << "the view, after the rest was typed and committed the table holds [" + stored + "]";
        // in the grid: "ann" typed into row 3 and not left
        form.single->setChecked(false);
        waitQuiet(15);
        const QModelIndex cell = grid->editModel()->index(form.rowOf("id", "3"), form.column("a"));
        grid->setFocus();
        grid->setCurrentIndex(cell);
        static_cast<QAbstractItemView*>(grid)->edit(cell);
        QApplication::processEvents();
        letters("ann");
        if (!data->beingEdited())
            wrong << "the grid: the tab does not say that a row is typed into";
        asked("the grid", "3", "1");
        letters("ie");
        form.key(Qt::Key_Return, "\r");
        recordFormStore(data, grid);
        stored = otherSession(held);
        if (stored != "1/abc/NULL/7 2/bobby/old/8 3/annie/x/9 4/abf/y/10")
            wrong << "the grid, after the rest was typed and committed the table holds [" + stored + "]";
        // with nothing typed the assistant's change is taken
        const QJsonObject free = call("edit_grid_row", { { "key", QJsonObject { { "id", "4" } } }, { "values", QJsonObject { { "a", "taken" } } } });
        waitQuiet(15);
        if (typing(free) || form.value(form.rowOf("id", "4"), "a").toString() != "taken")
            wrong << "with no row typed into, edit_grid_row was told " + said(free);
    }
    step("Data tab, the assistant while the user types into a row, in the single record view and in the grid: edit_grid_row, trigger_action, "
         "set_control and open_tab are refused and say why, a cursor moved by something else comes back, and what the user types on goes into the row it was typed into",
         wrong.isEmpty(), wrong.join("; "));

    // ---- Add with a row typed into: that row is posted and the new one is there at once, in the reading the grid has
    wrong.clear();
    again();
    {
        on("1");
        add->trigger();
        wait(500);
        form.typeLine("id", "7");
        form.typeLine("a", "wish");
        const QPointer<toResultModelEdit> reading = grid->editModel();
        add->trigger();
        const int atOnce = reading && grid->editModel() == reading ? reading->rowCount() : -1;
        wait(500);
        waitQuiet(15);
        toResultModelEdit *model = grid->editModel();
        const bool same = reading && model == reading && model->state() == toResultModelEdit::Ready;
        int fresh = 0;
        for (int r = 0; same && r < model->rowCount(); ++r)
            fresh += model->rowAdded(r) ? 1 : 0;
        const int at = same ? grid->currentIndex().row() : -1, seven = same ? form.rowOf("id", "7") : -1;
        const bool onNew = at >= 0 && model->rowUntouched(at), posted = seven >= 0 && !model->rowAdded(seven) && data->hasUncommitted();
        if (!same || atOnce != 6 || model->rowCount() != 6 || fresh != 1 || !onNew || !posted)
            wrong << QString("the same reading %1; rows when Add came back %2, then %3, new ones among them %4; the cursor is on the new row %5; "
                             "the row typed before is posted %6").arg(same).arg(atOnce).arg(model ? model->rowCount() : -1).arg(fresh).arg(onNew).arg(posted);
        form.single->setChecked(false);
        if (data->hasUncommitted())
        {
            data->rollbackPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
        }
        ready();
        const QString left = otherSession("select count(*) from " + table);
        if (left != "4")
            wrong << "after the rollback the table holds " + left + " rows";
    }
    step("Data tab: Add with a row typed into posts that row and shows the new one at once, in the same reading of the table",
         wrong.isEmpty(), wrong.join("; "));

    // ---- Read Only
    wrong.clear();
    again();
    QCheckBox *readOnly = nullptr;
    for (QCheckBox *box : data->findChildren<QCheckBox*>())
        if (box->text().remove(QChar('&')) == "Read Only")
            readOnly = box;
    if (!readOnly)
        wrong << "the Data tab has no Read Only";
    else
    {
        const bool was = readOnly->isChecked();
        readOnly->setChecked(true);
        on("1");
        form.typeLine("a", "zz");
        form.clickLine("b");
        form.key(editKey());
        form.key(Qt::Key_Z, "z");
        form.key(Qt::Key_Return, "\r");
        form.clickLine("a");
        form.key(Qt::Key_Delete);
        wait(300);
        if (shows() != "abc/NULL/7" || holds("1") != "abc/NULL/7" || waiting() != 0 || del->isEnabled() || add->isEnabled() || duplicate->isEnabled())
            wrong << QString("with Read Only on the view shows [%1], row 1 holds [%2], %3 changes wait; Delete, Add, Duplicate are on: %4 %5 %6")
                     .arg(shows(), holds("1")).arg(waiting()).arg(del->isEnabled()).arg(add->isEnabled()).arg(duplicate->isEnabled());
        // and off again: typed as before
        readOnly->setChecked(false);
        form.typeLine("a", "on");
        wait(200);
        if (holds("1") != "on/NULL/7")
            wrong << "with Read Only off again row 1 holds [" + holds("1") + "]";
        readOnly->setChecked(was);
    }
    // Oracle: a LOB is not typed over in its line
    QString lob;
    if (m_oracle)
    {
        form.single->setChecked(false);
        recordFormStore(data, grid);
        const QString big = "TORA_RECORD_LOB";
        otherSession("drop table " + big + " purge");
        otherSession("create table " + big + " as select 1 id, to_clob(rpad('0123456789', 4000, '0123456789')) big, cast('t' as varchar2(20)) t from dual");
        const auto gone = qScopeGuard([=, this]() { otherSession("drop table " + big + " purge"); });
        browser->refresh();
        waitQuiet(15);
        toResultTableData *lobData = nullptr;
        toResultTableViewEdit *lobGrid = nullptr;
        if (openData(browser, big, lobData, lobGrid))
        {
            RecordForm lobs(lobData, lobGrid);
            if (lobs.show("id", "1"))
            {
                wait(300);
                const bool open = lobs.line("big").flags() & Qt::ItemIsEditable;
                lobs.typeLine("big", "z");
                lobs.typeLine("t", "u");
                wait(200);
                const qsizetype changes = lobGrid->editModel()->changes().size();
                lobs.single->setChecked(false);
                wait(300);
                recordFormStore(lobData, lobGrid);
                lob = otherSession("select dbms_lob.getlength(big) || '/' || t from " + big);
                if (open || changes != 1 || lob != "4000/u")
                    wrong << QString("a CLOB: its line is open for typing %1, %2 changes waited, the table holds [%3]").arg(open).arg(changes).arg(lob);
            }
            else
                wrong << "the view did not show the row with the CLOB";
        }
        else
            wrong << "the Data tab of the table with the CLOB did not open";
    }
    else
    {
        form.single->setChecked(false);
        wait(300);
        recordFormStore(data, grid);
    }
    stored = otherSession(held);
    step(m_oracle ? "Data tab, single record view: Read Only holds in it, and a CLOB is not typed over" : "Data tab, single record view: Read Only holds in it",
         wrong.isEmpty() && stored == "1/on/NULL/7 2/abd/old/8 3/abe/x/9 4/abf/y/10", wrong.join("; ") + " the table holds [" + stored + "]");
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
}

void toSmokeTest::recordFormRefreshTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_gone" : "TORA_FORM_GONE";
    m_doing = "record form " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (name varchar(20), city varchar(20), id int primary key)");
    otherSession("insert into " + table + " values ('Ann', 'Oslo', 1), ('Bob', 'Rome', 2)");
    const QString held = m_pg ? "select string_agg(name || '/' || city, ' ' order by id) from " + table
                         : "select group_concat(concat(name, '/', city) order by id separator ' ') from " + table;
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        otherSession("drop table " + table);
        return;
    }
    RecordForm form(data, grid);
    const bool shown = form.show("name", "Ann");
    wait(300);
    // The rows are read again: the old ones go at once, the new ones come
    // with the event loop. What the user presses meanwhile arrives first.
    toResultRecord *view = form.record();
    QAction *const next = form.act("Go to next row"), *const previous = form.act("Go to previous row"), *const duplicate = form.act("Duplicate an existing record");
    const bool all = shown && view && next && previous && duplicate && form.single;
    form.clickLine("name");
    data->refreshWarn();
    // (given to the view itself: the rows must not come before the keys)
    if (view)
        for (const int code : { editKey(), int(Qt::Key_A), int(Qt::Key_Return), int(Qt::Key_Tab), int(Qt::Key_Delete) })
        {
            QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier, code == Qt::Key_A ? QString("a") : QString());
            QApplication::sendEvent(view, &press);
        }
    if (next)
        next->trigger();
    if (form.single)
    {
        form.single->setChecked(false);
        form.single->setChecked(true);
        form.single->setChecked(false);
    }
    // and in the grid
    if (previous)
        previous->trigger();
    if (duplicate)
        duplicate->trigger();
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() >= 2; }, 20);
    waitQuiet(15);
    const int rows = grid->editModel() ? grid->editModel()->rowCount() : -1;
    const bool edited = grid->editModel() && grid->editModel()->changed();
    const QString stored = otherSession(held);
    step("Data tab: keys and buttons pressed while the rows are read again do no harm, in the single record view and in the grid",
         all && rows == 2 && !edited && stored == "Ann/Oslo Bob/Rome",
         QString("all pressed %1; %2 rows shown, edited %3; the table holds [%4]").arg(all).arg(rows).arg(edited).arg(stored));
    if (edited)
        grid->revertChanges();
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// Bytes are shown as hexadecimal digits. As a text they are another value:
// no editor may take them for one and write that back.
void toSmokeTest::binaryNotTextTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_bytes" : "TORA_FORM_BYTES";
    m_doing = "bytes of " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, b " + (m_pg ? "bytea" : "blob") + ", t varchar(20))");
    otherSession("insert into " + table + " values (1, " + (m_pg ? "decode('41ff8042', 'hex')" : "x'41FF8042'") + ", 'old')");
    const QString held = m_pg ? "select encode(b, 'hex') || '/' || t from " + table : "select concat(lower(hex(b)), '/', t) from " + table;
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        otherSession("drop table " + table);
        return;
    }
    RecordForm form(data, grid);
    // (asked for anew each time: putting edits back may read the rows again)
    const auto cell = [&](const char *heading) { return grid->editModel()->index(0, form.column(heading)); };
    const auto hex = [&]() { return QString::fromLatin1(form.value(0, "b").toByteArray().toHex()); };
    QStringList wrong;
    if (form.value(0, "b").typeId() != QMetaType::QByteArray)
        wrong << QString("the value is no bytes here but %1").arg(form.value(0, "b").typeName());

    // the grid: no editor in the cell, and no text taken for the value
    if (grid->editModel()->flags(cell("b")) & Qt::ItemIsEditable)
        wrong << "the cell is open for typing";
    if (grid->editModel()->setData(cell("b"), QString("A?B"), Qt::EditRole) || hex() != "41ff8042")
        wrong << "a text was taken for the value: " + hex();
    grid->revertChanges();
    waitQuiet(15);

    // the large editor: read only on the value, also when it comes to it from the column beside it
    const auto editorOf = [](toModelEditor &memo) -> QsciScintilla*
    {
        for (QsciScintilla *each : memo.findChildren<QsciScintilla*>())
            if (each->objectName() != "memoJson")
                return each;
        return nullptr;
    };
    {
        toModelEditor memo(grid, grid->editModel(), cell("b"), false, false);
        QsciScintilla *editor = editorOf(memo);
        if (!editor || !editor->isReadOnly() || editor->text() != "41ff8042")
            wrong << QString("the large editor on the value: read only %1, shows [%2]").arg(editor && editor->isReadOnly()).arg(editor ? editor->text().left(20) : QString());
    }
    {
        toModelEditor memo(grid, grid->editModel(), cell("t"), false, false);
        memo.previousColumn();
        QsciScintilla *editor = editorOf(memo);
        const bool closed = editor && editor->isReadOnly();
        const QString shows = editor ? editor->text().left(20) : QString();
        if (editor)
        {
            editor->setText("typed");
            editor->setModified(true);
        }
        memo.store();
        if (!closed || shows != "41ff8042" || hex() != "41ff8042")
            wrong << QString("the large editor come from the next column: read only %1, shows [%2], the value then %3").arg(closed).arg(shows, hex());
    }
    grid->revertChanges();
    waitQuiet(15);

    // the single record view: the line shows the digits and is not typed into;
    // the column beside it is
    qsizetype waiting = -1;
    if (form.show("id", "1"))
    {
        wait(300);
        const QModelIndex line = form.line("b");
        if (!line.isValid() || (line.flags() & Qt::ItemIsEditable) || line.data(Qt::DisplayRole).toString() != "41ff8042")
            wrong << QString("the view's line: open for typing %1, shows [%2]").arg(bool(line.flags() & Qt::ItemIsEditable)).arg(line.data(Qt::DisplayRole).toString().left(20));
        form.typeLine("b", "zz");
        if (hex() != "41ff8042")
            wrong << "typed over in the view: " + hex();
        form.typeLine("t", "new");
        wait(300);
        waiting = grid->editModel()->changes().size();
        form.single->setChecked(false);
        wait(300);
    }
    else
        wrong << "the view did not show";
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    step("Data tab: bytes are shown as hexadecimal digits and never edited as a text, in the grid, the large editor and the single record view",
         wrong.isEmpty() && waiting == 1 && stored == "41ff8042/new", QString("%1; changes waiting %2; the table holds [%3]").arg(wrong.join("; ")).arg(waiting).arg(stored));
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// A long text put into a short value, as a paste does it: the line editor of
// the cell and the field of the single record view take all of it
void toSmokeTest::editPasteTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_edit_paste" : "TORA_EDIT_PASTE";
    m_doing = "paste into " + table;
    const int length = 40000;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, note text, other text)");
    otherSession("insert into " + table + " values (1, 'short', 'brief')");
    const QString held = "select concat(length(note), right(note, 1), '/', length(other), right(other, 1)) from " + table;
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        otherSession("drop table " + table);
        return;
    }
    RecordForm form(data, grid);
    const QString pasted = QString(length - 1, QChar('A')) + "Z";
    const auto ends = [](const QString &text) { return QString("%1 characters ending in %2").arg(text.size()).arg(text.right(1)); };

    // in its cell
    const QModelIndex cell = grid->editModel()->index(0, form.column("note"));
    QString inCell = "no line editor";
    {
        QStyleOptionViewItem option;
        QAbstractItemDelegate *delegate = grid->itemDelegateForIndex(cell);
        QWidget *editor = delegate->createEditor(grid->viewport(), option, cell);
        delegate->setEditorData(editor, cell);
        if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
        {
            line->selectAll();
            line->insert(pasted);   // what Paste does with the clipboard's text
            delegate->setModelData(editor, grid->editModel(), cell);
            inCell = ends(cell.data(Qt::EditRole).toString());
        }
        delete editor;
    }
    // in the single record view
    QString inForm = "no line";
    if (form.show("id", "1"))
    {
        wait(300);
        toResultRecord *view = form.record();
        const QModelIndex line = form.line("other");
        if (view && line.isValid())
        {
            QStyleOptionViewItem option;
            QAbstractItemDelegate *delegate = view->itemDelegateForIndex(line);
            QWidget *editor = delegate->createEditor(view->viewport(), option, line);
            delegate->setEditorData(editor, line);
            if (QLineEdit *field = qobject_cast<QLineEdit*>(editor))
            {
                field->selectAll();
                field->insert(pasted);
                delegate->setModelData(editor, view->model(), line);
                inForm = ends(form.value(0, "other").toString());
            }
            delete editor;
        }
        form.single->setChecked(false);
        wait(300);
    }
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    const QString whole = QString("%1 characters ending in Z").arg(length);
    step("Data tab: a text of 40,000 characters pasted over a short value is taken whole, in the cell and in the single record view",
         inCell == whole && inForm == whole && stored == QString("%1Z/%1Z").arg(length),
         QString("in the cell %1; in the form %2; the table holds [%3]").arg(inCell, inForm, stored));
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// The large editor: NULL ticked and saved, with nothing typed, is NULL in the cell
void toSmokeTest::memoNullTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_memo_null" : "TORA_MEMO_NULL";
    m_doing = "large editor on " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, a varchar(20), b varchar(20), c varchar(20))");
    otherSession("insert into " + table + " values (1, 'abc', 'kept', null)");
    const QString held = "select concat(coalesce(a, 'NULL'), '/', coalesce(b, 'NULL'), '/', coalesce(c, 'NULL')) from " + table;
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        otherSession("drop table " + table);
        return;
    }
    RecordForm form(data, grid);
    const auto cell = [&](const char *heading) { return grid->editModel()->index(0, form.column(heading)); };
    const auto save = [](toModelEditor &memo)
    {
        for (QAction *action : memo.findChildren<QAction*>())
            if (action->text() == "Save changes")
            {
                action->trigger();
                return true;
            }
        return false;
    };
    QStringList wrong;
    // NULL ticked, nothing typed, Save changes
    {
        toModelEditor memo(grid, grid->editModel(), cell("a"), false, false);
        QCheckBox *box = memo.findChild<QCheckBox*>();
        if (!box || box->isChecked())
            wrong << "no NULL box, or ticked on a value";
        else
            box->click();
        if (!save(memo))
            wrong << "no Save changes";
    }
    if (!form.value(0, "a").isNull())
        wrong << "NULL ticked and saved: the cell holds [" + form.value(0, "a").toString() + "]";
    // NULL ticked and unticked again: nothing is changed
    const qsizetype before = grid->editModel()->changes().size();
    {
        toModelEditor memo(grid, grid->editModel(), cell("b"), false, false);
        if (QCheckBox *box = memo.findChild<QCheckBox*>())
        {
            box->click();
            box->click();
        }
        save(memo);
    }
    if (grid->editModel()->changes().size() != before || form.value(0, "b").toString() != "kept")
        wrong << QString("NULL ticked and unticked: %1 more change(s), the cell holds [%2]").arg(grid->editModel()->changes().size() - before).arg(form.value(0, "b").toString());
    // the box of a NULL unticked and saved: an empty text, no longer NULL
    {
        toModelEditor memo(grid, grid->editModel(), cell("c"), false, false);
        QCheckBox *box = memo.findChild<QCheckBox*>();
        if (!box || !box->isChecked())
            wrong << "the box of a NULL is not ticked";
        else
            box->click();
        save(memo);
    }
    if (form.value(0, "c").isNull())
        wrong << "the box of a NULL unticked and saved: the cell still holds NULL";
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    step("Data tab, large editor: NULL ticked and saved without a key typed stores NULL; ticked and unticked changes nothing; unticked on a NULL stores an empty text",
         wrong.isEmpty() && stored == "NULL/kept/", wrong.join("; ") + " the table holds [" + stored + "]");
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// A key that is a time with more digits of a second than the driver gives:
// two rows that differ in those digits only read alike, and a change or a
// delete by that key would go to the other one. MySQL and MariaDB: a
// DATETIME(6). PostgreSQL: any timestamp in a build without libpq, which the
// test has this build stand in for.
// A Post the server answered with warnings says them, and the grid shows
// what is stored: MySQL and MariaDB store a number rounded to the column's
// decimals and say so in a warning, also in a strict session.
void toSmokeTest::postWarningsTest(toBrowser *browser)
{
    if (!m_mysql)
        return;
    const QString table = "TORA_POST_WARN";
    m_doing = "post warnings " + table;
    const QString name = "Data tab, MySQL: a Post the server answered with warnings says them, and the grid shows what is stored";
    const QString holds = "select group_concat(concat(id, '=', amount, '/', coalesce(note, '')) order by id separator ' ') from " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, amount decimal(5,2), note varchar(20))");
    otherSession("insert into " + table + " values (1, 1.00, 'a'), (2, 2.00, 'b')");
    const auto said = [&]()
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    browser->refresh();
    waitQuiet(15);
    if (!openData(browser, table, data, grid))
    {
        step(name, false, "the Data tab did not open");
        return;
    }
    RecordForm form(data, grid);
    const auto set = [&](const QString &id, const QString &heading, const QString &text)
    {
        const int row = form.rowOf("id", id);
        return row >= 0 && grid->editModel()->setData(grid->editModel()->index(row, form.column(heading)), text, Qt::EditRole);
    };
    const auto shown = [&](const QString &id, const QString &heading)
    {
        const int row = form.rowOf("id", id);
        return row < 0 ? QString("no row") : grid->editModel()->index(row, form.column(heading)).data(Qt::EditRole).toString();
    };
    const auto post = [&]()
    {
        said();
        data->save();
        waitUntil([&] { return !grid->editModel() || !grid->editModel()->changed(); }, 15);
        // (the status line gets its text at the next turn of the event loop)
        waitQuiet(15);
        wait(500);
        return said();
    };
    QStringList wrong, did;

    // a change that fits: no warning
    bool typed = set("1", "note", "fits");
    QString line = post();
    if (!typed || !line.contains("1 updated") || line.contains("warning"))
        wrong << QString("a change that fits (typed %1): %2").arg(typed).arg(line);

    // a number with more decimals than the column: stored rounded, with a warning
    typed = set("1", "amount", "1.555");
    line = post();
    if (!typed || !line.contains("1 updated") || !line.contains("1 warning") || !line.contains("amount") || shown("1", "amount") != "1.56")
        wrong << QString("a number rounded by the server (typed %1), the grid shows %2: %3").arg(typed).arg(shown("1", "amount"), line);
    else
        did << line;

    // two cells of two rows, each with its warning, and a new row with one
    typed = set("1", "amount", "3.333") && set("2", "amount", "4.444");
    line = post();
    if (!typed || !line.contains("2 updated") || !line.contains("2 warnings") || shown("1", "amount") != "3.33" || shown("2", "amount") != "4.44")
        wrong << QString("two rows rounded (typed %1), the grid shows %2 and %3: %4").arg(typed).arg(shown("1", "amount"), shown("2", "amount"), line);
    grid->setCurrentIndex(grid->editModel()->index(form.rowOf("id", "2"), form.column("id")));
    grid->addRecord();
    wait(300);
    const int draft = grid->currentIndex().row();
    typed = grid->editModel()->setData(grid->editModel()->index(draft, form.column("id")), "3", Qt::EditRole)
            && grid->editModel()->setData(grid->editModel()->index(draft, form.column("amount")), "5.678", Qt::EditRole);
    line = post();
    if (!typed || !line.contains("1 added") || !line.contains("1 warning") || shown("3", "amount") != "5.68")
        wrong << QString("a new row rounded (typed %1), the grid shows %2: %3").arg(typed).arg(shown("3", "amount"), line);

    // and after it a Post without one says none
    typed = set("2", "note", "plain");
    line = post();
    if (!typed || !line.contains("1 updated") || line.contains("warning"))
        wrong << QString("the Post after it (typed %1): %2").arg(typed).arg(line);
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString stored = otherSession(holds);
    if (stored != "1=3.33/fits 2=4.44/plain 3=5.68/")
        wrong << "the table holds " + stored;
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") + "; the table holds " + stored : wrong.join(" | "));
    otherSession("drop table if exists " + table);
}

// The step above alone, in a Schema Browser of its own
void toSmokeTest::postWarningsAlone()
{
    if (!m_mysql)
        return;
    toBrowser *browser = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Schema Browser" && tool->canHandle(*m_connection))
            browser = qobject_cast<toBrowser*>(tool->createWindow());
    waitQuiet(15);
    if (!browser)
    {
        step("Data tab, a Post with warnings: a Schema Browser is there", false);
        return;
    }
    postWarningsTest(browser);
    toWorkSpaceSingle::Instance().closeToolWidget(browser);
    wait(300);
}

// A posted row is read back by its key: the grid holds and shows what the
// table holds, where the row stood, and nothing else is read.
void toSmokeTest::readBackTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_read_back" : "TORA_READ_BACK";
    m_doing = "read back " + table;
    const auto runAll = [&](const QStringList &statements)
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
    const QString drop = m_oracle ? "begin execute immediate 'drop table " + table + " purge'; exception when others then null; end;"
                                  : "drop table if exists " + table;
    const auto tidy = [&]()
    {
        runAll({ drop });
        if (m_pg)
            runAll({ "drop function if exists tora_read_back_f()" });
    };
    tidy();
    // a trigger sets two columns at every change, and gives the row another key when it is told to
    QStringList make;
    make << "create table " + table + " (id integer primary key, note varchar(20), amount " + (m_oracle ? "number(7,2)" : "decimal(7,2)")
            + ", stamp integer default 0, shout varchar(20))"
         << "insert into " + table + " (id, note, amount) values (1, 'one', 1)" << "insert into " + table + " (id, note, amount) values (2, 'two', 2)"
         << "insert into " + table + " (id, note, amount) values (3, 'three', 3)";
    if (m_oracle)
        make << "begin execute immediate 'create or replace trigger TORA_READ_BACK_T before update on " + table + " for each row begin ' || chr(58) || "
                "'new.stamp := ' || chr(58) || 'old.stamp + 1; ' || chr(58) || 'new.shout := upper(' || chr(58) || 'new.note); if ' || chr(58) || "
                "'new.note = ''move'' then ' || chr(58) || 'new.id := ' || chr(58) || 'old.id + 100; end if; end;'; end;";
    else if (m_pg)
        make << "create function tora_read_back_f() returns trigger language plpgsql as $$ begin new.stamp := old.stamp + 1; new.shout := upper(new.note); "
                "if new.note = 'move' then new.id := old.id + 100; end if; return new; end $$"
             << "create trigger tora_read_back_t before update on " + table + " for each row execute function tora_read_back_f()";
    else
        make << "create trigger TORA_READ_BACK_T before update on " + table + " for each row begin set new.stamp = old.stamp + 1, new.shout = upper(new.note); "
                "if new.note = 'move' then set new.id = old.id + 100; end if; end";
    const QString problem = runAll(make);
    const QString name = "Data tab: a posted row is read back by its key and shows what the table holds, where it stood";
    const auto said = [&]()
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    browser->refresh();
    waitQuiet(15);
    if (!problem.isEmpty() || !openData(browser, table, data, grid))
    {
        step(name, false, problem.isEmpty() ? QString("the Data tab did not open") : "the table could not be made: " + problem.simplified().left(200));
        tidy();
        return;
    }
    RecordForm form(data, grid);
    const auto set = [&](const QString &id, const QString &heading, const QString &text)
    {
        const int row = form.rowOf("id", id);
        return row >= 0 && grid->editModel()->setData(grid->editModel()->index(row, form.column(heading)), text, Qt::EditRole);
    };
    // (a row's place is asked for as long as the rows are those of one reading)
    const auto shown = [&](const QString &id, bool place = false)
    {
        const int row = form.rowOf("id", id);
        if (row < 0)
            return QString("no row %1").arg(id);
        QStringList cells;
        for (const char *heading : { "note", "stamp", "shout" })
            cells << grid->editModel()->index(row, form.column(heading)).data(Qt::EditRole).toString();
        return (place ? QString("%1@%2:").arg(id).arg(row) : id + ":") + cells.join("/");
    };
    const auto post = [&]()
    {
        said();
        data->save();
        waitUntil([&] { return !grid->editModel() || !grid->editModel()->changed(); }, 15);
        waitQuiet(15);
        wait(500);
        return said();
    };
    const auto holds = [&]()
    {
        const QString cells = m_oracle || m_pg ? "id || '=' || note || '/' || stamp || '/' || shout" : "concat(id, '=', note, '/', stamp, '/', shout)";
        return otherSession(m_pg ? "select string_agg(" + cells + ", ' ' order by id) from " + table
                          : m_oracle ? "select listagg(" + cells + ", ' ') within group (order by id) from " + table
                          : "select group_concat(" + cells + " order by id separator ' ') from " + table);
    };
    const auto statements = [&]()
    {
        QPlainTextEdit *log = data->findChild<QPlainTextEdit*>("Logging");
        return log ? int(log->toPlainText().count("UPDATE ", Qt::CaseInsensitive)) : -1;
    };
    QStringList wrong, did;
    // the reading the grid has: no other one may take its place
    const QPointer<toResultModelEdit> first = grid->editModel();

    // 1. what the trigger set is in the grid after the Post, in the same row
    bool typed = set("2", "note", "second");
    QString line = post();
    if (!typed || !line.contains("1 updated") || shown("2", true) != "2@1:second/1/SECOND")
        wrong << QString("after one cell (typed %1) the grid has [%2]: %3").arg(typed).arg(shown("2", true), line.left(120));
    else
        did << "one cell: " + shown("2", true);

    // 2. two cells of one row are one statement: the trigger ran once
    const int before = statements();
    typed = set("1", "note", "first") && set("1", "amount", "1.5");
    line = post();
    if (!typed || !line.contains("1 updated") || shown("1", true) != "1@0:first/1/FIRST" || statements() - before != 1)
        wrong << QString("after two cells of one row (typed %1) the grid has [%2], %3 statement(s): %4").arg(typed).arg(shown("1", true))
                 .arg(statements() - before).arg(line.left(120));
    else
        did << "two cells, one statement: " + shown("1", true);

    // 3. the same row again before the Commit, and after it: it is as it was read
    typed = set("2", "note", "again");
    line = post();
    const QString uncommitted = shown("2", true);
    if (first != grid->editModel() || grid->editModel()->rowCount() != 3)
        wrong << QString("the rows were read anew by a Post, or their number changed (%1 rows)").arg(grid->editModel() ? grid->editModel()->rowCount() : -1);
    // (the Commit reads the rows again)
    data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 3; }, 15);
    said();
    const QPointer<toResultModelEdit> second = grid->editModel();
    const bool typedAfter = set("2", "note", "after");
    const QString lineAfter = post();
    if (!typed || !typedAfter || !line.contains("1 updated") || !lineAfter.contains("1 updated") || uncommitted != "2@1:again/2/AGAIN"
            || shown("2") != "2:after/3/AFTER")
        wrong << QString("the same row again (typed %1, %2): before the Commit [%3] %4; after it [%5] %6").arg(typed).arg(typedAfter)
                 .arg(uncommitted, line.left(120), shown("2"), lineAfter.left(120));
    else
        did << "the same row twice more: " + shown("2");

    // 4. a key that was changed, and the row changed again in the next Post
    typed = set("3", "id", "30");
    line = post();
    const bool typedThen = set("30", "note", "thirty");
    const QString lineThen = post();
    if (!typed || !typedThen || !line.contains("1 updated") || !lineThen.contains("1 updated") || shown("30") != "30:thirty/2/THIRTY")
        wrong << QString("a changed key (typed %1, %2): [%3] %4 | %5").arg(typed).arg(typedThen).arg(shown("30"), line.left(100), lineThen.left(100));

    // 5. the trigger gives the row another key. Oracle finds it by its address,
    // PostgreSQL by the key it returns; elsewhere it is not found again, says so,
    // and takes no change until the rows are read
    typed = set("1", "note", "move");
    line = post();
    QString refusedLine;
    bool refused = false;
    if (m_oracle || m_pg)
    {
        if (!typed || !line.contains("1 updated") || shown("101") != "101:move/2/MOVE")
            wrong << QString("a key the trigger changed (typed %1): [%2] %3").arg(typed).arg(shown("101"), line.left(120));
    }
    else
    {
        const int row = form.rowOf("note", "move");
        const bool typedLost = row >= 0 && grid->editModel()->setData(grid->editModel()->index(row, form.column("amount")), "9", Qt::EditRole);
        said();
        data->save();
        waitQuiet(15);
        wait(500);
        refusedLine = said();
        refused = grid->editModel() && grid->editModel()->changed();
        if (!typed || !typedLost || !line.contains("1 updated") || !line.contains("not found again") || !refused || !refusedLine.contains("not been read back"))
            wrong << QString("a key the trigger changed (typed %1, %2; row %3): %4 | then, still in edit %5: %6").arg(typed).arg(typedLost).arg(row)
                     .arg(line.left(160)).arg(refused).arg(refusedLine.left(120));
        grid->revertChanges();
    }
    if (second != grid->editModel() || grid->editModel()->rowCount() != 3)
        wrong << QString("the rows were read anew by a Post after the Commit, or their number changed (%1 rows)")
                 .arg(grid->editModel() ? grid->editModel()->rowCount() : -1);
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString stored = holds();
    if (stored != "2=after/3/AFTER 30=thirty/2/THIRTY 101=move/2/MOVE")
        wrong << "the table holds " + stored;
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") + "; the table holds " + stored : wrong.join(" | "));
    if (grid)
        grid->revertChanges();
    tidy();
}

// A Post that added a row reads that row back and nothing else: the row stays
// where it was typed, with what the table holds, and the cursor goes on from
// where it is.
void toSmokeTest::addedStaysTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_add_stays" : "TORA_ADD_STAYS";
    const QString typedKey = m_pg ? "tora_add_typed" : "TORA_ADD_TYPED";
    const QString noKey = m_pg ? "tora_add_nokey" : "TORA_ADD_NOKEY";
    m_doing = "added row stays " + table;
    const auto runAll = [&](const QStringList &statements)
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
    const auto dropOf = [&](const QString &name)
    {
        return m_oracle ? "begin execute immediate 'drop table " + name + " purge'; exception when others then null; end;"
                        : "drop table if exists " + name;
    };
    // (PostgreSQL: a table with a rule in place of some of its INSERTs)
    const QString ruled = "tora_add_rule", ruledTo = "tora_add_rule_far";
    const auto tidy = [&]()
    {
        runAll({ dropOf(table), dropOf(typedKey), dropOf(noKey) });
        if (m_pg)
            runAll({ dropOf(ruled), dropOf(ruledTo) });
    };
    tidy();
    QStringList make;
    make << "create table " + table + (m_oracle ? " (ID number generated by default as identity primary key, NOTE varchar2(60), AMOUNT number(5,2), STAMP number default 7)"
                                       : m_pg ? " (id int generated by default as identity primary key, note varchar(60), amount decimal(5,2), stamp int default 7)"
                                              : " (ID int auto_increment primary key, NOTE varchar(60), AMOUNT decimal(5,2), STAMP int default 7)");
    for (int i = 1; i <= 8; ++i)
        make << QString("insert into %1 (note, amount) values ('r%2', %2)").arg(table).arg(i);
    make << "create table " + typedKey + " (code varchar(10) primary key, note varchar(20))" << "insert into " + typedKey + " values ('A', 'a')"
         << "create table " + noKey + " (note varchar(20))" << "insert into " + noKey + " values ('there')";
    if (m_pg)
        make << "create table " + ruled + " (id int primary key, note varchar(20))" << "create table " + ruledTo + " (id int primary key, note varchar(20))"
             << "insert into " + ruled + " values (1, 'there')"
             << "create rule " + ruled + "_far as on insert to " + ruled + " where new.id > 100 do instead insert into " + ruledTo + " values (new.id, new.note)"
             << "create rule " + ruled + "_kept as on update to " + ruled + " where new.id > 100 do instead nothing";
    const QString problem = runAll(make);
    const QString name = "Data tab: after a row is added and posted nothing in the grid moves, the row shows what the table holds, and the keys go on from where the cursor is";
    const auto said = [&]()
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    const auto all = [&](const QString &of, const QString &cells, const QString &by)
    {
        return otherSession(m_pg ? "select string_agg(" + cells + ", ' ' order by " + by + ") from " + of
                          : m_oracle ? "select listagg(" + cells + ", ' ') within group (order by " + by + ") from " + of
                          : "select group_concat(" + cells + " order by " + by + " separator ' ') from " + of);
    };
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    browser->refresh();
    waitQuiet(15);
    if (!problem.isEmpty() || !openData(browser, table, data, grid))
    {
        step(name, false, problem.isEmpty() ? QString("the Data tab did not open") : "the tables could not be made: " + problem.simplified().left(200));
        tidy();
        return;
    }
    QStringList wrong, did;
    const auto post = [&]()
    {
        said();
        data->save();
        waitQuiet(15);
        wait(500);
        return said();
    };
    {
        RecordForm form(data, grid);
        QAction *add = form.act("Add a new record");
        const auto cell = [&](int row, const char *heading) { return grid->editModel()->index(row, form.column(heading)).data(Qt::EditRole).toString(); };
        const auto type = [&](const QString &text)
        {
            for (const QChar c : text)
                form.key(Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
            form.key(Qt::Key_Return, "\r");
            wait(200);
        };
        // the reading the grid has: no other one may take its place
        const QPointer<toResultModelEdit> first = grid->editModel();
        const int second = form.rowOf("note", "r2");
        if (!add || second != 1 || grid->editModel()->rowCount() != 8)
            wrong << QString("no Add a new record, or the rows are not as made (r2 in row %1 of %2)").arg(second).arg(grid->editModel()->rowCount());
        else
        {
            // 1. a row added under r2 and typed into; Down leaves and posts it, Down again, and what is typed goes into r4
            grid->setFocus();
            grid->setCurrentIndex(grid->editModel()->index(second, form.column("note")));
            add->trigger();
            wait(500);
            waitQuiet(15);
            type("new");
            said();
            form.key(Qt::Key_Down);
            wait(800);
            waitQuiet(15);
            const QString posted = said();
            form.key(Qt::Key_Down);
            wait(300);
            const QModelIndex at = grid->currentIndex();
            type("typed");
            form.key(Qt::Key_Down);
            wait(800);
            waitQuiet(15);
            const QString then = said();
            const bool same = first == grid->editModel() && grid->editModel()->rowCount() == 9;
            const QString shows = same ? QString("%1/%2/%3").arg(cell(2, "id"), cell(2, "note"), cell(2, "stamp")) : QString("another reading");
            if (!posted.contains("1 added") || !then.contains("1 updated") || !same || at.row() != 4 || at.column() != form.column("note")
                    || shows != "9/new/7" || cell(4, "note") != "typed" || cell(0, "note") != "r1")
                wrong << QString("after the new row the cursor went to row %1, column %2 (of 4, %3); the new row shows [%4], row 4 [%5], row 0 [%6]; "
                                 "the same reading: %7; said [%8] then [%9]")
                         .arg(at.row()).arg(at.column()).arg(form.column("note")).arg(shows, same ? cell(4, "note") : QString(), same ? cell(0, "note") : QString())
                         .arg(same).arg(posted.left(110), then.left(110));
            else
                did << "the new row stays in row 2 as [" + shows + "], the text typed after two Downs is in r4";

            // 2. the new row has its key: it is changed again at once; a number the database rounds shows as stored
            if (same)
            {
                const bool typed = grid->editModel()->setData(grid->editModel()->index(2, form.column("note")), "newer", Qt::EditRole)
                                   && grid->editModel()->setData(grid->editModel()->index(5, form.column("amount")), "1.555", Qt::EditRole);
                const QString line = post();
                if (!typed || !line.contains("2 updated") || first != grid->editModel() || cell(5, "amount") != "1.56" || cell(2, "note") != "newer")
                    wrong << QString("the new row changed again, and a number rounded (typed %1): the same reading %2, the grid has [%3] and [%4]: %5")
                             .arg(typed).arg(first == grid->editModel()).arg(first == grid->editModel() ? cell(2, "note") : QString(),
                                  first == grid->editModel() ? cell(5, "amount") : QString(), line.left(160));
            }
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = all(table, m_oracle || m_pg ? "id || '=' || note" : "concat(id, '=', note)", "id");
        if (stored != "1=r1 2=r2 3=r3 4=typed 5=r5 6=r6 7=r7 8=r8 9=newer")
            wrong << "the table holds " + stored;
        const QString rounded = otherSession("select amount from " + table + " where note = 'r5'");
        if (!rounded.startsWith("1.56"))
            wrong << "the amount of r5 is " + rounded;
    }

    // 3. a key that is typed: a row the database refuses stays in edit and stores nothing; put right, it is
    // added, read back, and changed again at once. Its text is one a statement could take for its own.
    data = nullptr;
    grid = nullptr;
    if (!openData(browser, typedKey, data, grid))
        wrong << "the Data tab of the table with a typed key did not open";
    else
    {
        RecordForm form(data, grid);
        const QString text = ":y<int,out> 'q' &z";
        grid->setCurrentIndex(grid->editModel()->index(0, form.column("code")));
        grid->addRecord();
        wait(300);
        const int draft = grid->currentIndex().row();
        bool typed = grid->editModel()->setData(grid->editModel()->index(draft, form.column("code")), "A", Qt::EditRole)
                     && grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), text, Qt::EditRole);
        const QString refusedLine = post();
        const bool still = grid->editModel()->changed();
        const QString meanwhile = all(typedKey, m_oracle || m_pg ? "code || '=' || note" : "concat(code, '=', note)", "code");
        typed = typed && grid->editModel()->setData(grid->editModel()->index(draft, form.column("code")), "B", Qt::EditRole);
        const QString line = post();
        const QPointer<toResultModelEdit> reading = grid->editModel();
        const bool again = grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), "changed", Qt::EditRole);
        const QString lineAgain = post();
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = all(typedKey, m_oracle || m_pg ? "code || '=' || note" : "concat(code, '=', note)", "code");
        const QString kept = otherSession("select count(*) from " + typedKey + " where code = 'B'");
        if (!typed || !still || refusedLine.contains("1 added") || refusedLine.contains("ORA-06512") || meanwhile != "A=a" || !line.contains("1 added")
                || line.contains("not found again") || !again || !lineAgain.contains("1 updated") || stored != "A=a B=changed" || kept != "1")
            wrong << QString("a typed key (typed %1, %2): refused [%3], still in edit %4, the table then [%5]; put right [%6]; changed again [%7]; the table holds [%8]")
                     .arg(typed).arg(again).arg(refusedLine.left(140)).arg(still).arg(meanwhile, line.left(140), lineAgain.left(120), stored);
        else
            did << "a refused row stays in edit, put right it is added and changed again";
    }

    // 4. a table without a key: the row is added and stays as typed, and the line says that it shows what was typed
    if (!m_oracle)
    {
        data = nullptr;
        grid = nullptr;
        if (!openData(browser, noKey, data, grid))
            wrong << "the Data tab of the table without a key did not open";
        else
        {
            RecordForm form(data, grid);
            const QPointer<toResultModelEdit> reading = grid->editModel();
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
            grid->addRecord();
            wait(300);
            const int draft = grid->currentIndex().row();
            const bool typed = grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), "added", Qt::EditRole);
            const QString line = post();
            const bool same = reading == grid->editModel() && grid->editModel()->rowCount() == 2;
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            const QString stored = all(noKey, "note", "note");
            if (!typed || !line.contains("1 added") || line.contains("not found again") || !line.contains("show what was typed") || !same
                    || stored != "added there")
                wrong << QString("a table without a key (typed %1): the same reading %2, said [%3], the table holds [%4]").arg(typed).arg(same).arg(line.left(200), stored);
        }
    }

    // 5. PostgreSQL, a table that takes no RETURNING: the row is added all the same, and the line says that it shows what was typed;
    //    a row there is changed all the same
    if (m_pg)
    {
        data = nullptr;
        grid = nullptr;
        if (!openData(browser, ruled, data, grid))
            wrong << "the Data tab of the table with a rule did not open";
        else
        {
            RecordForm form(data, grid);
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
            grid->addRecord();
            wait(300);
            const int draft = grid->currentIndex().row();
            const bool typed = grid->editModel()->setData(grid->editModel()->index(draft, form.column("id")), "7", Qt::EditRole)
                               && grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), "ruled", Qt::EditRole);
            const QString line = post();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            const QString stored = all(ruled, "id || '=' || note", "id");
            if (!typed || !line.contains("1 added") || !line.contains("show what was typed") || stored != "1=there 7=ruled")
                wrong << QString("a table with a rule on INSERT (typed %1): said [%2], the table holds [%3]").arg(typed).arg(line.left(200), stored);
            const RecordForm now(data, grid);
            const int there = now.rowOf("note", "there");
            const bool retyped = there >= 0 && grid->editModel()->setData(grid->editModel()->index(there, now.column("note")), "moved", Qt::EditRole);
            const QString changeLine = post();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            const QString changed = all(ruled, "id || '=' || note", "id");
            if (!retyped || !changeLine.contains("1 updated") || changed != "1=moved 7=ruled")
                wrong << QString("a table with a rule on UPDATE (typed %1): said [%2], the table holds [%3]").arg(retyped).arg(changeLine.left(200), changed);
        }
    }
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (grid)
        grid->revertChanges();
    wait(300);
    tidy();
}

// After a Post the rows are where they were: a click with Shift marks the rows
// that are seen, what is typed right after a Post the server remarked on is
// kept, and a row whose key a trigger gives is read back by that key where the
// database returns it.
// PostgreSQL: a change or a new row that the table refuses is sent once. It
// is sent again, without RETURNING, only where the table has a rule in the
// statement's place, which the server says by its code for the error and not
// by the words of the message.
void toSmokeTest::refusedOnceTest(toBrowser *browser)
{
    if (!m_pg)
        return;
    m_doing = "a refused post is sent once";
    const QString table = "tora_refused_once", counter = "tora_refused_once_n";
    const QString name = "Data tab, PostgreSQL: a change and a new row that a trigger refuses with words naming 0A000 are sent once each, the "
                         "trigger's words are shown and the table is as it was";
    const auto tidy = [&]()
    {
        otherSession("drop table if exists " + table);
        otherSession("drop function if exists tora_refused_once_f()");
        otherSession("drop sequence if exists " + counter);
    };
    tidy();
    const auto gone = qScopeGuard(tidy);
    QStringList made;
    made << otherSession("create sequence " + counter)
         << otherSession("create table " + table + " (id int primary key, name varchar(40))")
         << otherSession("insert into " + table + " values (1, 'one')")
         // (a sequence's number stays when the statement is undone: it counts how often the row was sent)
         << otherSession("create function tora_refused_once_f() returns trigger language plpgsql as $$ begin perform nextval('" + counter + "'); "
                         "raise exception 'item 0A000 is not sold' using errcode = 'P0001'; end $$")
         << otherSession("create trigger " + table + "_biu before insert or update on " + table
                         + " for each row execute function tora_refused_once_f()");
    const auto sent = [&]() { return otherSession("select case when is_called then last_value else 0 end from " + counter).toInt(); };
    const auto said = [&]()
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
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (made.join(' ').contains("error") || !openData(browser, table, data, grid))
    {
        step(name, false, "the table could not be made or its Data page did not open: " + made.join(' ').left(200));
        return;
    }
    const RecordForm form(data, grid);
    QAction *add = form.act("Add a new record");
    const auto post = [&]()
    {
        said();
        data->save();
        wait(800);
        waitQuiet(15);
        const QString heard = said();
        data->cancelEdit();
        wait(300);
        waitQuiet(15);
        return heard;
    };
    // a change
    const bool changed = grid->editModel() && grid->editModel()->rowCount() == 1
                         && grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), "changed", Qt::EditRole);
    const QString atChange = post();
    const int afterChange = sent();
    // a new row
    bool typed = false;
    if (add && grid->editModel())
    {
        grid->setFocus();
        grid->setCurrentIndex(grid->editModel()->index(0, form.column("name")));
        add->trigger();
        wait(500);
        waitQuiet(15);
        const int row = grid->currentIndex().row();
        typed = grid->editModel()->rowCount() == 2 && grid->editModel()->setData(grid->editModel()->index(row, form.column("id")), "2", Qt::EditRole)
                && grid->editModel()->setData(grid->editModel()->index(row, form.column("name")), "new", Qt::EditRole);
    }
    const QString atAdd = post();
    const int afterAdd = sent();
    const QString holds = otherSession("select string_agg(id || ':' || name, ' ' order by id) from " + table);
    if (data->hasUncommitted())
        data->rollbackPosted();
    step(name, changed && typed && atChange.contains("item 0A000 is not sold") && atAdd.contains("item 0A000 is not sold") && afterChange == 1
                   && afterAdd == 2 && holds == "1:one",
         QString("change typed %1 and sent %2 time(s), said [%3]; new row typed %4 and sent %5 time(s), said [%6]; the table holds [%7]")
             .arg(changed).arg(afterChange).arg(atChange.left(110)).arg(typed).arg(afterAdd - afterChange).arg(atAdd.left(110), holds));
}

void toSmokeTest::afterPostTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_after_post" : "TORA_AFTER_POST";
    const QString byTrigger = m_pg ? "tora_after_trig" : "TORA_AFTER_TRIG";
    const QString counted = "TORA_AFTER_AUTO";
    const QString taken = m_pg ? "tora_after_taken" : "TORA_AFTER_TAKEN";
    const QString texted = m_pg ? "tora_after_text" : "TORA_AFTER_TEXT";
    const QString versions = "tora_after_versions";
    m_doing = "after a post " + table;
    const QString name = "Data tab: after a row is added and posted a click with Shift marks the rows seen between the cursor and the click; what is typed right "
                         "after a Post is kept, also one the server remarked on; a row whose key a trigger gives is read back where the database returns the key, "
                         "and otherwise says that it was not, and takes no change until Refresh; a row whose typed key a trigger turns into another is not "
                         "taken for the row that has the typed key; a text key changed in its case only is the row's key; a row that leaves its old "
                         "version behind under the old key is found by the key the database returns";
    const auto runAll = [&](const QStringList &statements)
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
    const auto dropOf = [&](const QString &name)
    {
        return m_oracle ? "begin execute immediate 'drop table " + name + " purge'; exception when others then null; end;"
                        : "drop table if exists " + name;
    };
    const auto tidy = [&]()
    {
        runAll({ dropOf(table), dropOf(byTrigger), dropOf(taken), dropOf(texted) });
        if (m_pg)
            runAll({ dropOf(versions), "drop function if exists tora_after_trig_key()", "drop function if exists tora_after_taken_key()",
                     "drop function if exists tora_after_versions_new()", "drop function if exists tora_after_versions_old()" });
        if (m_mysql)
            runAll({ dropOf(counted) });
    };
    tidy();
    const bool maria = m_mysql && otherSession("select version()").contains("mariadb", Qt::CaseInsensitive);
    QStringList make;
    make << "create table " + table + (m_oracle ? " (ID number primary key, NOTE varchar2(20), AMOUNT number(5,2))" : " (id int primary key, note varchar(20), amount decimal(5,2))");
    for (int i = 1; i <= 8; ++i)
        make << QString("insert into %1 (id, note, amount) values (%2, 'r%2', %2)").arg(table).arg(i);
    // (MySQL and MariaDB: the key is one the server counts, unless the trigger gives it)
    make << "create table " + byTrigger + (m_oracle ? " (ID number primary key, N number, NOTE varchar2(20))"
                                           : m_mysql ? " (id int auto_increment primary key, n int, note varchar(20))"
                                                     : " (id int primary key, n int, note varchar(20))")
         << "insert into " + byTrigger + " values (1, 0, 'a')";
    if (m_oracle)
        make << "create or replace trigger " + byTrigger + "_BI before insert on " + byTrigger + " for each row begin :new.ID := :new.N + 100; end;";
    else if (m_pg)
        make << "create function tora_after_trig_key() returns trigger language plpgsql as $$ begin new.id := new.n + 100; return new; end $$"
             << "create trigger " + byTrigger + "_bi before insert on " + byTrigger + " for each row execute function tora_after_trig_key()";
    else
        make << "create trigger " + byTrigger + "_BI before insert on " + byTrigger + " for each row set new.id = if(new.n is null, new.id, new.n + 100)"
             // a row with the number 0, which a 0 typed into a counted key does not become
             << "create table " + counted + " (id int auto_increment primary key, note varchar(20))"
             << "insert into " + counted + " values (1, 'a'), (-1, 'zero')" << "update " + counted + " set id = 0 where id = -1";
    // a table whose trigger gives a row the key 50 when it is given the key 5, which another row has
    make << "create table " + taken + (m_oracle ? " (ID number primary key, NOTE varchar2(20))" : " (id int primary key, note varchar(20))")
         << "insert into " + taken + " values (1, 'one')" << "insert into " + taken + " values (5, 'five')";
    if (m_oracle)
        make << "create or replace trigger " + taken + "_BU before update on " + taken
                + " for each row begin if :new.ID = 5 and :old.ID <> 5 then :new.ID := 50; end if; end;";
    else if (m_pg)
        make << "create function tora_after_taken_key() returns trigger language plpgsql as "
                "$$ begin if new.id = 5 and old.id <> 5 then new.id := 50; end if; return new; end $$"
             << "create trigger " + taken + "_bu before update on " + taken + " for each row execute function tora_after_taken_key()";
    else
        make << "create trigger " + taken + "_BU before update on " + taken + " for each row set new.id = if(new.id = 5 and old.id <> 5, 50, new.id)";
    // a table with a text for its key
    make << "create table " + texted + (m_oracle ? " (ID varchar2(10) primary key, NOTE varchar2(20))" : " (id varchar(10) primary key, note varchar(20))")
         << "insert into " + texted + " values ('abc', 'one')" << "insert into " + texted + " values ('x', 'two')";
    // a table that keeps the old version of a changed row under the old key, and gives the row the next version
    if (m_pg)
        make << "create table " + versions + " (id int, ver int, note varchar(20), primary key (id, ver))"
             << "insert into " + versions + " values (1, 1, 'first')"
             << "create function tora_after_versions_new() returns trigger language plpgsql as $$ begin new.ver := old.ver + 1; return new; end $$"
             << "create function tora_after_versions_old() returns trigger language plpgsql as "
                "$$ begin insert into " + versions + " values (old.id, old.ver, old.note); return null; end $$"
             << "create trigger " + versions + "_bu before update on " + versions + " for each row execute function tora_after_versions_new()"
             << "create trigger " + versions + "_au after update on " + versions + " for each row execute function tora_after_versions_old()";
    const QString problem = runAll(make);
    const auto said = [&]()
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    const auto all = [&](const QString &of, const QString &cells)
    {
        return otherSession(m_pg ? "select string_agg(" + cells + ", ' ' order by id) from " + of
                          : m_oracle ? "select listagg(" + cells + ", ' ') within group (order by id) from " + of
                          : "select group_concat(" + cells + " order by id separator ' ') from " + of);
    };
    const QString pair = m_oracle || m_pg ? "id || '=' || note" : "concat(id, '=', note)";
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    browser->refresh();
    waitQuiet(15);
    if (!problem.isEmpty() || !openData(browser, table, data, grid))
    {
        step(name, false, problem.isEmpty() ? QString("the Data tab did not open") : "the tables could not be made: " + problem.simplified().left(200));
        tidy();
        return;
    }
    QStringList wrong, did;
    const auto post = [&]()
    {
        said();
        data->save();
        waitQuiet(15);
        wait(500);
        return said();
    };
    {
        RecordForm form(data, grid);
        QAction *add = form.act("Add a new record");
        const int note = form.column("note");
        const auto cell = [&](int row, const char *heading) { return grid->editModel()->index(row, form.column(heading)).data(Qt::EditRole).toString(); };
        const auto type = [&](const QString &text)
        {
            for (const QChar c : text)
                form.key(Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
            form.key(Qt::Key_Return, "\r");
            wait(200);
        };
        const QPointer<toResultModelEdit> first = grid->editModel();
        const int second = form.rowOf("note", "r2");
        if (!add || second != 1 || grid->editModel()->rowCount() != 8)
            wrong << QString("no Add a new record, or the rows are not as made (r2 in row %1 of %2)").arg(second).arg(grid->editModel()->rowCount());
        else
        {
            // 1. a row added under r2 and left with Down; a click with Shift on r6 marks r3 to r6
            grid->setFocus();
            grid->setCurrentIndex(grid->editModel()->index(second, note));
            add->trigger();
            wait(500);
            waitQuiet(15);
            const int draft = grid->currentIndex().row();
            const bool typed = grid->editModel()->setData(grid->editModel()->index(draft, form.column("id")), "9", Qt::EditRole)
                               && grid->editModel()->setData(grid->editModel()->index(draft, note), "new", Qt::EditRole);
            grid->setCurrentIndex(grid->editModel()->index(draft, note));
            said();
            form.key(Qt::Key_Down);
            wait(800);
            waitQuiet(15);
            const QString posted = said();
            const bool same = first == grid->editModel() && grid->editModel()->rowCount() == 9;
            QStringList marked;
            if (same)
            {
                const QModelIndex sixth = grid->editModel()->index(form.rowOf("note", "r6"), note);
                // (rowOf moves nothing: the cursor is where Down left it)
                QWidget *on = grid->viewport(), *top = on->window();
                const QPoint at = grid->visualRect(sixth).center();
                if (QWindow *native = top->windowHandle())
                {
                    static int stamp = 900000;
                    stamp += 1000;
                    qt_handleMouseEvent(native, on->mapTo(top, at), on->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::ShiftModifier, stamp);
                    QApplication::processEvents();
                    qt_handleMouseEvent(native, on->mapTo(top, at), on->mapToGlobal(at), Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::ShiftModifier, stamp + 50);
                    QApplication::processEvents();
                }
                wait(300);
                for (const QModelIndex &each : grid->selectionModel()->selectedIndexes())
                    marked << each.sibling(each.row(), note).data(Qt::EditRole).toString();
                marked.removeDuplicates();
                marked.sort();
            }
            if (!typed || !posted.contains("1 added") || !same || marked.join(' ') != "r3 r4 r5 r6")
                wrong << QString("Shift and a click after an added row (typed %1): the same reading %2, marked [%3], said [%4]").arg(typed).arg(same).arg(marked.join(' '), posted.left(120));
            else
                did << "Shift and a click mark r3 to r6";
            grid->clearSelection();

            // 2. a number the database rounds, the row left with Down, and text typed at once: it is in the row the cursor went to
            if (same)
            {
                const int seventh = form.rowOf("note", "r7");
                grid->setFocus();
                grid->setCurrentIndex(grid->editModel()->index(seventh, note));
                const bool given = grid->editModel()->setData(grid->editModel()->index(seventh, form.column("amount")), "1.555", Qt::EditRole);
                said();
                form.key(Qt::Key_Down);
                type("kept");
                wait(1200);
                waitQuiet(15);
                const QString remarked = said();
                const QString line = post();
                const bool still = first == grid->editModel();
                const int eighth = still ? form.rowOf("id", "8") : -1;
                if (!given || !still || eighth < 0 || cell(eighth, "note") != "kept" || cell(seventh, "amount") != "1.56" || (m_mysql && !remarked.contains("warning")))
                    wrong << QString("typed right after a Post (given %1): the same reading %2, row 8 shows [%3], the amount of row 7 [%4]; said [%5] then [%6]")
                             .arg(given).arg(still).arg(eighth < 0 ? QString("no row") : cell(eighth, "note"), still ? cell(seventh, "amount") : QString(), remarked.left(140), line.left(100));
                else
                    did << "what is typed right after a Post is kept";
            }
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = all(table, pair);
        if (stored != "1=r1 2=r2 3=r3 4=r4 5=r5 6=r6 7=r7 8=kept 9=new")
            wrong << "the table holds " + stored;
    }

    // 3. the key is a trigger's: read back where the database returns it; where it does not, the row says so
    data = nullptr;
    grid = nullptr;
    if (!openData(browser, byTrigger, data, grid))
        wrong << "the Data tab of the table with a trigger's key did not open";
    else
    {
        RecordForm form(data, grid);
        const bool returned = !m_mysql || maria;
        // (MySQL: a row whose number the server counts first, in the same session: that number is not the next row's)
        QString numbered = "2";
        if (m_mysql)
        {
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
            grid->addRecord();
            wait(300);
            const int first = grid->currentIndex().row();
            grid->editModel()->setData(grid->editModel()->index(first, form.column("note")), "gen", Qt::EditRole);
            const QString said = post();
            numbered = grid->editModel()->index(first, form.column("id")).data(Qt::EditRole).toString();
            if (!said.contains("1 added") || said.contains("not found again") || numbered != "2")
                wrong << QString("a key the server counts: the row shows the key [%1], said [%2]").arg(numbered, said.left(140));
        }
        grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
        grid->addRecord();
        wait(300);
        const int draft = grid->currentIndex().row();
        const bool typed = grid->editModel()->setData(grid->editModel()->index(draft, form.column("n")), "5", Qt::EditRole)
                           && grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), "trig", Qt::EditRole);
        const QString line = post();
        const QString key = grid->editModel()->index(draft, form.column("id")).data(Qt::EditRole).toString();
        const bool again = grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), "again", Qt::EditRole);
        const QString lineAgain = post();
        const bool waits = grid->editModel()->changed();
        if (waits)
            grid->revertChanges();
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = all(byTrigger, pair);
        const QString gen = m_mysql ? QString(" 2=gen") : QString();
        // (not read back, the row shows no key: above all not the one the server counted for the row before it)
        const bool right = returned
                           ? !line.contains("not found again") && key == "105" && lineAgain.contains("1 updated") && !waits && stored == "1=a" + gen + " 105=again"
                           : line.contains("not found again") && key.isEmpty() && !lineAgain.contains("updated") && lineAgain.contains("Refresh") && waits
                             && stored == "1=a" + gen + " 105=trig";
        if (!typed || !again || !line.contains("1 added") || !right)
            wrong << QString("a key given by a trigger (typed %1, %2; the database returns the key: %3): said [%4], the row's key shows [%5]; changed again [%6], "
                             "still in edit %7; the table holds [%8]").arg(typed).arg(again).arg(returned).arg(line.left(170), key, lineAgain.left(170)).arg(waits).arg(stored);
        else
            did << (returned ? "a trigger's key is read back" : "a trigger's key the database does not return: the row says so and waits for Refresh");
    }
    // 4. MySQL and MariaDB: a 0 typed into a key the server counts is the next number, and the row with the number 0 is another one
    if (m_mysql)
    {
        data = nullptr;
        grid = nullptr;
        if (!openData(browser, counted, data, grid))
            wrong << "the Data tab of the table with a counted key did not open";
        else
        {
            RecordForm form(data, grid);
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
            grid->addRecord();
            wait(300);
            const int draft = grid->currentIndex().row();
            const bool typed = grid->editModel()->setData(grid->editModel()->index(draft, form.column("id")), "0", Qt::EditRole)
                               && grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), "typed", Qt::EditRole);
            const QString line = post();
            const QString shows = grid->editModel()->index(draft, form.column("id")).data(Qt::EditRole).toString() + "="
                                  + grid->editModel()->index(draft, form.column("note")).data(Qt::EditRole).toString();
            const bool again = grid->editModel()->setData(grid->editModel()->index(draft, form.column("note")), "again", Qt::EditRole);
            const QString lineAgain = post();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            const QString stored = all(counted, pair);
            if (!typed || !again || !line.contains("1 added") || shows != "2=typed" || !lineAgain.contains("1 updated") || stored != "0=zero 1=a 2=again")
                wrong << QString("a 0 typed into a counted key (typed %1, %2): the new row shows [%3], said [%4] then [%5]; the table holds [%6]")
                         .arg(typed).arg(again).arg(shows, line.left(120), lineAgain.left(120), stored);
            else
                did << "a 0 typed into a counted key is the next number's row";
        }
    }

    // 5. a key typed that another row has, and a trigger gives the row another one: by its address (Oracle) the
    // row is found again; by its key it is not looked for, and the row that has the typed key is left alone
    data = nullptr;
    grid = nullptr;
    if (!openData(browser, taken, data, grid))
        wrong << "the Data tab of the table whose trigger changes a key did not open";
    else
    {
        RecordForm form(data, grid);
        const int mine = form.rowOf("note", "one");
        const bool typed = mine >= 0 && grid->editModel()->setData(grid->editModel()->index(mine, form.column("id")), "5", Qt::EditRole);
        const QString line = post();
        const QString shows = mine < 0 ? QString() : grid->editModel()->index(mine, form.column("id")).data(Qt::EditRole).toString() + "="
                                                     + grid->editModel()->index(mine, form.column("note")).data(Qt::EditRole).toString();
        const bool again = mine >= 0 && grid->editModel()->setData(grid->editModel()->index(mine, form.column("note")), "changed", Qt::EditRole);
        const QString lineAgain = post();
        const bool waits = grid->editModel()->changed();
        if (waits)
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = all(taken, pair);
        // (found again where the database says which row it is: by its address on Oracle, by the key PostgreSQL returns)
        const bool right = m_oracle || m_pg ? shows == "50=one" && lineAgain.contains("1 updated") && !waits && stored == "5=five 50=changed"
                                    : line.contains("not found again") && !lineAgain.contains("updated") && lineAgain.contains("Refresh") && waits
                                      && stored == "5=five 50=one";
        if (!typed || !again || !right)
            wrong << QString("a typed key that a trigger changed (typed %1, %2): the row shows [%3], said [%4] then [%5]; the table holds [%6]")
                     .arg(typed).arg(again).arg(shows, line.left(130), lineAgain.left(130), stored);
        else
            did << "a row whose typed key a trigger changed is not taken for the row that has the typed key";
    }

    // 6. a text key changed in its case only: where the database takes both spellings for one key, the row
    // that has the new key before the change is the row itself
    data = nullptr;
    grid = nullptr;
    if (!openData(browser, texted, data, grid))
        wrong << "the Data tab of the table with a text for its key did not open";
    else
    {
        RecordForm form(data, grid);
        const int mine = form.rowOf("note", "one");
        const bool typed = mine >= 0 && grid->editModel()->setData(grid->editModel()->index(mine, form.column("id")), "ABC", Qt::EditRole);
        const QString line = post();
        const QString shows = mine < 0 ? QString() : grid->editModel()->index(mine, form.column("id")).data(Qt::EditRole).toString() + "="
                                                     + grid->editModel()->index(mine, form.column("note")).data(Qt::EditRole).toString();
        const bool again = mine >= 0 && grid->editModel()->setData(grid->editModel()->index(mine, form.column("note")), "changed", Qt::EditRole);
        const QString lineAgain = post();
        if (grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = all(texted, pair);
        if (!typed || !again || line.contains("not found again") || shows != "ABC=one" || !lineAgain.contains("1 updated") || stored != "ABC=changed x=two")
            wrong << QString("a text key changed in its case (typed %1, %2): the row shows [%3], said [%4] then [%5]; the table holds [%6]")
                     .arg(typed).arg(again).arg(shows, line.left(130), lineAgain.left(130), stored);
        else
            did << "a text key changed in its case only is the row's key";
    }
    // 7. PostgreSQL: the changed row has another key afterwards, and the old key is its old version's: the row
    // in the grid is the changed one, and Delete takes that one
    data = nullptr;
    grid = nullptr;
    if (!m_pg)
        ;
    else if (!openData(browser, versions, data, grid))
        wrong << "the Data tab of the table that keeps old versions did not open";
    else
    {
        RecordForm form(data, grid);
        const int mine = form.rowOf("note", "first");
        const bool typed = mine >= 0 && grid->editModel()->setData(grid->editModel()->index(mine, form.column("note")), "second", Qt::EditRole);
        const QString line = post();
        const QString shows = mine < 0 ? QString() : grid->editModel()->index(mine, form.column("ver")).data(Qt::EditRole).toString() + "="
                                                     + grid->editModel()->index(mine, form.column("note")).data(Qt::EditRole).toString();
        if (mine >= 0)
        {
            grid->setCurrentIndex(grid->editModel()->index(mine, form.column("note")));
            grid->selectRow(mine);
            grid->deleteRecord();
        }
        const QString lineDeleted = post();
        if (grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString stored = otherSession("select string_agg(ver || '=' || note, ' ' order by ver) from " + versions);
        if (!typed || !line.contains("1 updated") || shows != "2=second" || !lineDeleted.contains("1 deleted") || stored != "1=first")
            wrong << QString("a row that leaves its old version behind (typed %1): the row shows [%2], said [%3] then [%4]; the table holds [%5]")
                     .arg(typed).arg(shows, line.left(130), lineDeleted.left(130), stored);
        else
            did << "a changed row is found by the key the database returns, not by the old one";
    }
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (grid)
        grid->revertChanges();
    wait(300);
    tidy();
}

// The step above alone, in a Schema Browser of its own
void toSmokeTest::readBackAlone()
{
    toBrowser *browser = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Schema Browser" && tool->canHandle(*m_connection))
            browser = qobject_cast<toBrowser*>(tool->createWindow());
    waitQuiet(15);
    if (!browser)
    {
        step("Data tab, a row read back: a Schema Browser is there", false);
        return;
    }
    readBackTest(browser);
    addedStaysTest(browser);
    afterPostTest(browser);
    refusedOnceTest(browser);
    toWorkSpaceSingle::Instance().closeToolWidget(browser);
    wait(300);
}

void toSmokeTest::keyTimeTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_key_time" : "TORA_KEY_TIME";
    m_doing = "key time " + table;
    const QString holds = m_pg ? "select string_agg(to_char(ts, 'SS.US') || '=' || note, ' ' order by ts) from " + table
                          : "select group_concat(concat(date_format(ts, '%s.%f'), '=', note) order by ts separator ' ') from " + table;
    const auto make = [&](const QString &type, const QString &second)
    {
        otherSession("drop table if exists " + table);
        otherSession("create table " + table + " (ts " + type + " primary key, note varchar(20))");
        otherSession("insert into " + table + " values ('2026-01-02 03:04:05.123000', 'exact'), ('2026-01-02 03:04:05." + second + "', 'micro')");
    };
    const auto said = [&]()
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
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    const auto open = [&]()
    {
        browser->refresh();
        waitQuiet(15);
        return openData(browser, table, data, grid);
    };

    // a key the driver gives exactly: the row is found by it
    make(m_pg ? "timestamp" : "datetime(3)", m_pg ? "123456" : "124");
    QString exact = "the Data tab did not open";
    if (open())
    {
        RecordForm form(data, grid);
        const int row = form.rowOf("note", "micro");
        const bool set = row >= 0 && grid->editModel()->setData(grid->editModel()->index(row, form.column("note")), "changed", Qt::EditRole);
        recordFormStore(data, grid);
        exact = QString("set %1; the table holds [%2]; said: %3").arg(set).arg(otherSession(holds), said().left(120));
    }
    step("Data tab: a row whose key is a time the driver gives exactly is found by it and changed",
         exact.contains(m_pg ? "[05.123000=exact 05.123456=changed]" : "[05.123000=exact 05.124000=changed]"), exact);

    // one it gives rounded: nothing is changed, nothing deleted
    make(m_pg ? "timestamp" : "datetime(6)", "123456");
    const QString before = otherSession(holds);
    if (m_pg)
        qputenv("TORA_TEST_PG_WITHOUT_LIBPQ", "1");
    QStringList wrong;
    if (!open())
        wrong << "the Data tab did not open";
    else
    {
        // (read again as the build without libpq reads it)
        data->refreshWarn();
        waitQuiet(15);
        wait(800);
        RecordForm form(data, grid);
        said();
        const auto refused = [&](const QString &what)
        {
            wait(1500);
            waitQuiet(15);
            const QString heard = said(), after = otherSession(holds);
            if (!heard.contains("more digits of a second") || after != before)
                wrong << QString("%1: the table holds [%2], said: %3").arg(what, after, heard.left(160));
            data->cancelEdit();
            wait(400);
            said();
        };
        const auto micro = [&]() { return form.rowOf("note", "micro"); };
        if (micro() < 0)
            wrong << "the row is not in the grid";
        else
        {
            grid->setCurrentIndex(grid->editModel()->index(micro(), form.column("note")));
            grid->editModel()->setData(grid->editModel()->index(micro(), form.column("note")), "changed", Qt::EditRole);
            data->save();
            refused("changed in the grid");

            grid->setCurrentIndex(grid->editModel()->index(micro(), form.column("note")));
            grid->deleteRecord();
            data->save();
            refused("deleted in the grid");

            if (form.show("note", "micro"))
            {
                wait(300);
                form.typeLine("note", "form");
                wait(300);
                form.single->setChecked(false);
                wait(300);
                data->save();
                refused("changed in the single record view");
            }
            else
                wrong << "the single record view did not show";

            if (form.show("note", "micro"))
            {
                wait(300);
                if (QAction *del = form.act("Delete current record"))
                    del->trigger();
                refused("deleted in the single record view");
                form.single->setChecked(false);
                wait(300);
            }
        }
    }
    if (m_pg)
        qunsetenv("TORA_TEST_PG_WITHOUT_LIBPQ");
    step(QString("Data tab: a row whose key is a time with more digits of a second than the driver gives%1 is not changed and not deleted, "
                 "in the grid or the single record view: its twin that differs in those digits only is left alone, and the window says why")
         .arg(m_pg ? " (as in a build without libpq)" : ""),
         wrong.isEmpty() && before == "05.123000=exact 05.123456=micro",
         wrong.isEmpty() ? "the table holds [" + otherSession(holds) + "] after four tries" : before + " | " + wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// A key the Data tab does not read exactly, told by the column's type: a
// FLOAT (the server gives six digits), a time with more digits of a second
// than the driver gives, a TIMESTAMP in a time zone that sets its clocks
// back. A change or a delete by such a key goes to another row. Next door:
// the types that are read exactly, where the row is found and changed.
void toSmokeTest::keyTypesTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_key_type" : "TORA_KEY_TYPE";
    m_doing = "key types " + table;
    // the notes of the rows, in the order of the key
    const QString holds = m_pg ? "select coalesce(string_agg(note, ' ' order by k), 'none') from " + table
                          : "select coalesce(group_concat(note order by k separator ' '), 'none') from " + table;
    const auto said = [&]()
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
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong, did;
    // One table of two rows, "first" and "second" by their key. says empty:
    // the key is read exactly, and "first" is changed and then deleted, in the
    // grid. Otherwise nothing is changed or deleted, in the grid or the single
    // record view, and the window says why.
    const auto twins = [&](const QString &what, const QString &columns, const QString &first, const QString &second, const QString &says)
    {
        otherSession("drop table if exists " + table);
        const QString made = otherSession("create table " + table + " (" + columns + ")");
        otherChange("insert into " + table + " values (" + first + ", 'first')");
        otherChange("insert into " + table + " values (" + second + ", 'second')");
        const QString before = otherSession(holds);
        browser->refresh();
        waitQuiet(15);
        if (made.startsWith("error") || before != "first second" || !openData(browser, table, data, grid))
        {
            wrong << QString("%1: the table or its Data tab: %2 [%3]").arg(what, made.left(120), before);
            return;
        }
        RecordForm form(data, grid);
        said();
        const auto firstRow = [&]() { return form.rowOf("note", "first"); };
        if (firstRow() < 0)
        {
            wrong << what + ": the row is not in the grid";
            return;
        }
        if (says.isEmpty())
        {
            grid->setCurrentIndex(grid->editModel()->index(firstRow(), form.column("note")));
            grid->editModel()->setData(grid->editModel()->index(firstRow(), form.column("note")), "changed", Qt::EditRole);
            recordFormStore(data, grid);
            const QString changed = otherSession(holds), heard = said();
            const int row = form.rowOf("note", "changed");
            if (row >= 0)
            {
                grid->setCurrentIndex(grid->editModel()->index(row, form.column("note")));
                grid->deleteRecord();
                recordFormStore(data, grid);
            }
            const QString after = otherSession(holds);
            if (changed != "changed second" || after != "second")
                wrong << QString("%1: after the change the table holds [%2], after the delete [%3], said: %4 %5").arg(what, changed, after, heard.left(160), said().left(160));
            else
                did << what + ": found";
            return;
        }
        const auto refused = [&](const QString &how)
        {
            wait(1500);
            waitQuiet(15);
            const QString heard = said(), after = otherSession(holds);
            if (!heard.contains(says) || !heard.contains("Nothing was posted") || after != before)
                wrong << QString("%1, %2: the table holds [%3], said: %4").arg(what, how, after, heard.left(200));
            data->cancelEdit();
            wait(400);
            said();
        };
        grid->setCurrentIndex(grid->editModel()->index(firstRow(), form.column("note")));
        grid->editModel()->setData(grid->editModel()->index(firstRow(), form.column("note")), "changed", Qt::EditRole);
        data->save();
        refused("changed in the grid");

        grid->setCurrentIndex(grid->editModel()->index(firstRow(), form.column("note")));
        grid->deleteRecord();
        data->save();
        refused("deleted in the grid");

        if (form.show("note", "first"))
        {
            wait(300);
            form.typeLine("note", "form");
            wait(300);
            form.single->setChecked(false);
            wait(300);
            data->save();
            refused("changed in the single record view");
        }
        else
            wrong << what + ": the single record view did not show";
        if (form.show("note", "first"))
        {
            wait(300);
            if (QAction *del = form.act("Delete current record"))
                del->trigger();
            refused("deleted in the single record view");
            form.single->setChecked(false);
            wait(300);
        }
        if (data->hasUncommitted())
            data->rollbackPosted();
        wait(300);
        // The view on a row of such a key, and the rows read again with its
        // twin alone in the table: the twin's key reads the same, and the
        // view takes no row for the one it showed.
        if (form.show("note", "first"))
        {
            wait(300);
            said();
            otherChange("delete from " + table + " where note = 'first'");
            if (QAction *refresh = form.act("Refresh data"))
                refresh->trigger();
            wait(1500);
            waitQuiet(15);
            const toResultRecord *view = data->findChild<toResultRecord*>();
            const QString heard = said();
            if (!view || view->row() >= 0 || !view->note().contains("does not tell the row that was shown") || !heard.contains("does not tell"))
                wrong << QString("%1, the rows read again with the twin alone: the view shows row %2 (%3), its note: [%4], said: %5").arg(what)
                         .arg(view ? view->row() : -2)
                         .arg(view && view->row() >= 0 ? grid->editModel()->index(view->row(), form.column("note")).data(Qt::EditRole).toString() : "none")
                         .arg(view ? view->note().left(120) : QString(), heard.left(120));
            form.single->setChecked(false);
            wait(300);
        }
        did << what + ": refused";
    };
    const QString note = ", note varchar(20)";
    if (m_mysql)
    {
        const QString digits = "a FLOAT, of which the server gives six digits";
        twins("FLOAT, 1234567 and 1234570", "k float primary key" + note, "1234567", "1234570", digits);
        twins("FLOAT, 1.5 and 1.5000001", "k float primary key" + note, "1.5", "1.5000001", digits);
        twins("a key of an INT and a FLOAT", "id int, k float" + note + ", primary key (id, k)", "1, 1234567", "1, 1234570", digits);
        twins("TIME(6)", "k time(6) primary key" + note, "'03:04:05.123000'", "'03:04:05.123456'", "more digits of a second");
        twins("TIMESTAMP(6)", "k timestamp(6) primary key" + note, "'2026-01-02 03:04:05.123000'", "'2026-01-02 03:04:05.123456'", "more digits of a second");
        // the test has the session's time zone taken for one that sets its clocks back
        qputenv("TORA_TEST_MYSQL_ZONE_MOVES", "1");
        twins("TIMESTAMP in a time zone that sets its clocks back", "k timestamp primary key" + note, "'2026-11-01 05:30:00'", "'2026-11-01 06:30:00'",
              "a TIMESTAMP, read in a time zone that sets its clocks back");
        qunsetenv("TORA_TEST_MYSQL_ZONE_MOVES");
        // next door: read exactly
        twins("TIMESTAMP in this server's time zone", "k timestamp primary key" + note, "'2026-11-01 05:30:00'", "'2026-11-01 06:30:00'", QString());
        twins("TIMESTAMP(3)", "k timestamp(3) primary key" + note, "'2026-01-02 03:04:05.123'", "'2026-01-02 03:04:05.124'", QString());
        twins("TIME(3)", "k time(3) primary key" + note, "'03:04:05.123'", "'03:04:05.124'", QString());
        twins("DOUBLE, 1.5 and 1.5000000000000002", "k double primary key" + note, "1.5", "1.5000000000000002", QString());
        twins("DOUBLE, 1234567 and 1234570", "k double primary key" + note, "1234567", "1234570", QString());
        twins("DECIMAL(20,10)", "k decimal(20,10) primary key" + note, "1.5", "1.5000000001", QString());
    }
    else
    {
        // PostgreSQL gives a real as it holds it
        twins("real, 1234567 and 1234570", "k real primary key" + note, "1234567", "1234570", QString());
        twins("real, 1.5 and 1.5000001", "k real primary key" + note, "1.5", "1.5000001", QString());
        twins("double precision", "k double precision primary key" + note, "1.5", "1.5000000000000002", QString());
        twins("timestamp with time zone", "k timestamptz primary key" + note, "'2026-11-01 05:30:00+00'", "'2026-11-01 06:30:00+00'", QString());
        // a float while the server rounds what it gives (the test has the setting taken for 0)
        qputenv("TORA_TEST_PG_FLOAT_ROUNDED", "1");
        twins("double precision, the server taken to round it", "k double precision primary key" + note, "0.3", "0.1::float8 + 0.2::float8",
              "a float, of which the server gives rounded digits");
        qunsetenv("TORA_TEST_PG_FLOAT_ROUNDED");
        // a type that is on no list
        twins("money", "k money primary key" + note, "'1.50'", "'1.51'", "a type TOra does not know to read exactly");
        // next door: read exactly
        twins("numeric", "k numeric(20,10) primary key" + note, "1.5", "1.5000000001", QString());
        twins("uuid", "k uuid primary key" + note, "'00000000-0000-0000-0000-000000000001'", "'00000000-0000-0000-0000-000000000002'", QString());
        otherSession("drop table if exists " + table);
        otherSession("drop type if exists tora_key_mood");
        otherSession("drop domain if exists tora_key_count");
        otherSession("create type tora_key_mood as enum ('glad', 'sad')");
        otherSession("create domain tora_key_count as integer");
        twins("an enum", "k tora_key_mood primary key" + note, "'glad'", "'sad'", QString());
        twins("a domain over integer", "k tora_key_count primary key" + note, "1", "2", QString());
        otherSession("drop table if exists " + table);
        otherSession("drop type if exists tora_key_mood");
        otherSession("drop domain if exists tora_key_count");
    }
    // what the server says of time zones, where it knows them by name
    QString zones = "not asked";
    if (m_mysql)
    {
        try
        {
            toConnectionSubLoan session(*m_connection);
            const auto one = [&](const QString &sql)
            {
                toQuery query(session, sql, toQueryParams());
                const QString value = query.eof() ? QString("(none)") : (QString) query.readValue();
                while (!query.eof())
                    query.readValue();
                return value;
            };
            QStringList counted;
            QString unknown;
            for (const char *zone : { "+00:00", "+05:30", "Europe/Berlin", "America/New_York", "Asia/Tokyo" })
            {
                try
                {
                    one(QString("set time_zone = '%1'").arg(zone));
                    counted << QString("%1 %2").arg(zone, one(toQMySqlTraits::zoneMovesSql()));
                }
                catch (const QString &)
                {
                    unknown = "the server does not know time zones by name: Berlin, New York and Tokyo not asked";
                }
            }
            one("set time_zone = @@global.time_zone");
            zones = counted.join(", ") + (unknown.isEmpty() ? QString() : "; " + unknown);
            const bool named = unknown.isEmpty();
            bool right = zones.contains("+00:00 1") && zones.contains("+05:30 1");
            if (named)
                right = right && zones.contains("Asia/Tokyo 1") && !zones.contains("Europe/Berlin 1") && !zones.contains("America/New_York 1");
            if (!right)
                wrong << "the question about the time zone: " + zones;
        }
        catch (const QString &problem)
        {
            wrong << "the question about the time zone: " + problem;
        }
    }
    step(QString("Data tab: a key that is not read exactly, told by its type (%1), changes and deletes no row, in the grid or the single record view, and the "
                 "window says why; a key of a type that is read exactly finds its row")
         .arg(m_pg ? "none on PostgreSQL: a real is given as it is held" : "a FLOAT, a time with microseconds, a TIMESTAMP where clocks are set back"),
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") + (m_mysql ? "; time zones: " + zones : QString()) : wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// "Add a new record" with an edit still in the grid: the edit is posted, the
// new row is not, until something is typed into it
void toSmokeTest::addAfterEditTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_add_edit" : "TORA_ADD_EDIT";
    m_doing = "add after edit " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + (m_pg ? " (id int generated by default as identity primary key, note varchar(20))"
                                                 : " (id int auto_increment primary key, note varchar(20))"));
    otherSession("insert into " + table + " (note) values ('one'), ('two')");
    const QString holds = m_pg ? "select string_agg(coalesce(note, 'NULL'), ' ' order by id) from " + table
                          : "select group_concat(coalesce(note, 'NULL') order by id separator ' ') from " + table;
    const auto said = [&]()
    {
        QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    if (!openData(browser, table, data, grid))
        wrong << "the Data tab did not open";
    else
    {
        RecordForm form(data, grid);
        QAction *add = form.act("Add a new record");
        const auto note = [&](int row) { return grid->editModel()->index(row, form.column("note")); };
        // the new row waits in the grid, and nothing of it is in the changes posted
        const auto added = [&](const QString &what, const QString &posted)
        {
            wait(800);
            waitQuiet(15);
            const QString heard = said();
            const int row = grid->currentIndex().row();
            if (!heard.contains(posted) || !grid->editModel()->rowAdded(row) || grid->editModel()->changes().size() != 1
                    || grid->editModel()->changes().first().kind != toResultModelEdit::Add)
                wrong << QString("%1: said \"%2\", the cursor's row is %3 and %4 changes wait")
                         .arg(what, heard.left(120), grid->editModel()->rowAdded(row) ? "new" : "not new")
                         .arg(grid->editModel()->changes().size());
            return row;
        };
        said();
        if (!add || form.rowOf("note", "one") < 0)
            wrong << "no Add a new record, or the row is not in the grid";
        else
        {
            // an edited row, then Add
            grid->setCurrentIndex(note(form.rowOf("note", "one")));
            grid->editModel()->setData(note(form.rowOf("note", "one")), "edited", Qt::EditRole);
            add->trigger();
            int row = added("Add after an edit", "1 updated, 0 added, 0 deleted");
            // a new row that was typed into, then Add once more
            grid->editModel()->setData(note(row), "three", Qt::EditRole);
            add->trigger();
            added("Add after a new row was filled", "0 updated, 1 added, 0 deleted");
            // the single record view: a field typed into, then Add
            data->cancelEdit();
            wait(400);
            if (form.show("note", "two"))
            {
                wait(300);
                // (typed and not left: Add ends the typing first)
                form.typeLine("note", "form", false);
                wait(300);
                add->trigger();
                const int fresh = added("Add in the single record view", "1 updated, 0 added, 0 deleted");
                if (!form.record() || form.record()->row() != fresh)
                    wrong << "the single record view does not show the new row";
                form.single->setChecked(false);
                wait(300);
                // back in the grid the new row still waits
                const QString heard = said();
                if (heard.contains("Posted") || grid->editModel()->changes().size() != 1)
                    wrong << QString("the single record view closed: said \"%1\" and %2 changes wait")
                             .arg(heard.left(120)).arg(grid->editModel()->changes().size());
            }
            else
                wrong << "the single record view did not show";
            // the row nothing was typed into is given up; the rest is committed
            data->cancelEdit();
            wait(400);
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
        }
    }
    const QString after = otherSession(holds);
    step("Data tab: Add a new record with an edit still in the grid posts the edit and not the new row, in the grid and in the "
         "single record view: no empty row goes into the table",
         wrong.isEmpty() && after == "edited form three",
         "the table holds [" + after + "]" + (wrong.isEmpty() ? QString() : " | " + wrong.join(" | ")));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// Add pressed twice in the grid, a name typed after each with the keys: each
// name lands in its own new row, in a column of the table.
void toSmokeTest::addTwiceTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_add_twice" : "TORA_ADD_TWICE";
    m_doing = "add twice " + table;
    otherSession("drop table " + table);
    otherSession("create table " + table + (m_oracle ? " (ID number generated by default as identity primary key, NOTE varchar2(20))"
                                            : m_pg ? " (id int generated by default as identity primary key, note varchar(20))"
                                                   : " (ID int auto_increment primary key, NOTE varchar(20))"));
    otherChange("insert into " + table + " (note) values ('one')");
    otherChange("insert into " + table + " (note) values ('two')");
    const QString holds = m_oracle ? "select listagg(nvl(NOTE, 'NULL'), ' ') within group (order by ID) from " + table
                          : m_pg ? "select string_agg(coalesce(note, 'NULL'), ' ' order by id) from " + table
                                 : "select group_concat(coalesce(NOTE, 'NULL') order by ID separator ' ') from " + table;
    QStringList heard;
    const auto said = [&](const QString &when)
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage().simplified() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        heard << when + ": \"" + text.left(110) + "\"";
    };
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    if (!openData(browser, table, data, grid))
        wrong << "the Data tab did not open";
    else
    {
        RecordForm form(data, grid);
        QAction *add = form.act("Add a new record");
        const int one = form.rowOf("note", "one");
        if (!add || one < 0)
            wrong << "no Add a new record, or the row is not in the grid";
        else
        {
            grid->setFocus();
            grid->setCurrentIndex(grid->editModel()->index(one, form.column("note")));
            // Add, and a name typed; where the cursor went
            const auto addAndType = [&](const QString &name)
            {
                add->trigger();
                wait(800);
                waitQuiet(15);
                const QModelIndex at = grid->currentIndex();
                const bool own = grid->editModel() && grid->editModel()->ownColumns().contains(at.column()) && !grid->isColumnHidden(at.column());
                if (!at.isValid() || !grid->editModel()->rowAdded(at.row()) || !own)
                    wrong << QString("after Add for \"%1\" the cursor is in row %2 (%3), column %4 (%5)").arg(name).arg(at.row())
                             .arg(at.isValid() && grid->editModel()->rowAdded(at.row()) ? "new" : "not new").arg(at.column())
                             .arg(own ? "a column of the table" : "not a column of the table that shows");
                said("Add for " + name);
                for (const QChar c : name)
                    form.key(Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
                wait(200);
                heard << QString("typed %1: the cell holds [%2], %3 changes wait, focus in %4").arg(name, grid->currentIndex().data(Qt::EditRole).toString())
                         .arg(grid->editModel()->changes().size()).arg(QApplication::focusWidget() ? QApplication::focusWidget()->metaObject()->className() : "nothing");
            };
            addAndType("aaa");
            addAndType("bbb");
            form.key(Qt::Key_Return, "\r");
            wait(300);
            // off the new row: it is posted; then committed
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
            wait(800);
            waitQuiet(15);
            said("the new row left");
            heard << QString("uncommitted %1").arg(data->hasUncommitted());
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            said("committed");
        }
    }
    const QString after = otherSession(holds);
    step("Data tab: Add, a name typed, Add again, the next name typed: each name is in its own new row of the table, and after each Add the cursor "
         "stands in a column of the table that shows",
         wrong.isEmpty() && after == "one two aaa bbb", "[" + after + "]" + (wrong.isEmpty() ? QString() : " | " + wrong.join(" | "))
         + (wrong.isEmpty() && after == "one two aaa bbb" ? QString() : " | " + heard.mid(3).join("; ")));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// A new row names only the columns somebody gave a value: the key the
// database numbers, a default that may not be NULL, a default of a number and
// a computed column are the database's, in a row with one value typed and in
// a row with none.
// Oracle marks an XMLTYPE column as virtual in the dictionary, as it does a
// computed one. A duplicated row holds its XML all the same.
void toSmokeTest::duplicateXmlTest(toBrowser *browser)
{
    if (!m_oracle)
        return;
    const QString table = "TORA_COPY_XML";
    m_doing = "duplicate with XMLTYPE " + table;
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + " (ID number primary key, DOC xmltype, NOTED xmltype default xmltype('<d/>'), "
                                      "NAME varchar2(20), TWICE number generated always as (ID * 2) virtual)");
    otherChange("insert into " + table + " (ID, DOC, NOTED, NAME) values (1, xmltype('<a>one</a>'), xmltype('<n>1</n>'), 'one')");
    otherChange("insert into " + table + " (ID, DOC, NOTED, NAME) values (5, null, null, 'five')");
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QString found;
    if (made.startsWith("error") || !openData(browser, table, data, grid))
        found = "the table was not made or its Data tab did not open: " + made.left(120);
    else
    {
        // the row is copied, given a key of its own, posted and committed
        const auto copyOf = [&](const QString &id, const QString &as)
        {
            RecordForm form(data, grid);
            if (!waitUntil([&] { return grid->editModel() && form.rowOf("ID", id) >= 0; }, 10))
                return false;
            grid->setCurrentIndex(grid->editModel()->index(form.rowOf("ID", id), form.column("ID")));
            grid->duplicateRecord();
            const QModelIndex key = grid->editModel()->index(grid->currentIndex().row(), form.column("ID"));
            grid->editModel()->setData(key, as, Qt::EditRole);
            const bool posted = data->maybeSave();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            wait(800);
            waitQuiet(15);
            return posted;
        };
        const bool first = copyOf("1", "2");
        // next door: a row whose XML is NULL keeps NULL, not the column's default
        const bool second = copyOf("5", "6");
        const QString same = otherSession(QString("select case when count(*) = 1 then 'the XML of its source' else 'other XML' end from %1 a, %1 b "
                                                  "where a.ID = 1 and b.ID = 2 and xmlserialize(content a.DOC as varchar2(200)) = "
                                                  "xmlserialize(content b.DOC as varchar2(200)) and xmlserialize(content a.NOTED as varchar2(200)) = "
                                                  "xmlserialize(content b.NOTED as varchar2(200))").arg(table));
        found = QString("posted: %1, %2; 2 holds %3, %4; 6 holds %5").arg(first).arg(second).arg(same,
                        otherSession("select NAME || '/' || TWICE from " + table + " where ID = 2"),
                        otherSession("select case when DOC is null and NOTED is null then 'NULLs' else 'something' end || '/' || NAME || '/' || TWICE from "
                                     + table + " where ID = 6"));
    }
    step("Data tab, Oracle: the duplicate of a row with XMLTYPE columns holds their XML, a NULL stays NULL, and the computed column beside them "
         "is left to the database",
         found == "posted: 1, 1; 2 holds the XML of its source, one/4; 6 holds NULLs/five/12", found);
    otherSession("drop table " + table);
}

// Duplicate of a row the table holds: the database copies it when the copy
// is posted. What the grid does not show or shows shortened is in the copy,
// the source is read then, and a cell typed into the copy is stored as typed.
void toSmokeTest::duplicateKeyPartsTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_dup_parts" : "TORA_DUP_PARTS";
    m_doing = "duplicate, a key of two columns " + table;
    const QString name = "Data tab: the copy of a row with a key of two columns, one of them typed anew, is found again by its key and takes a "
                         "change at once";
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + " (A " + (m_oracle ? "number" : "int") + ", B " + (m_oracle ? "number" : "int")
                                      + ", NOTE varchar(20), primary key (A, B))");
    otherChange("insert into " + table + " values (1, 5, 'x')");
    const QString holds = m_oracle ? "select listagg(A || '/' || B || '/' || NOTE, ' ') within group (order by B) from " + table
                          : m_pg ? "select string_agg(a || '/' || b || '/' || note, ' ' order by b) from " + table
                          : "select group_concat(concat(a, '/', b, '/', note) order by b separator ' ') from " + table;
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (made.startsWith("error") || !openData(browser, table, data, grid))
    {
        step(name, false, "the table was not made or its Data tab did not open: " + made.left(120));
        otherSession("drop table " + table);
        return;
    }
    const auto said = [&]()
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    RecordForm form(data, grid);
    QAction *duplicate = form.act("Duplicate an existing record");
    waitUntil([&] { return grid->editModel() && form.rowOf("NOTE", "x") >= 0; }, 10);
    const int source = form.rowOf("NOTE", "x");
    QString first, second;
    bool made2 = false;
    if (duplicate && source >= 0)
    {
        grid->setCurrentIndex(grid->editModel()->index(source, form.column("B")));
        grid->selectRow(source);
        duplicate->trigger();
        wait(300);
        const int draft = grid->currentIndex().row();
        made2 = draft != source && grid->editModel()->rowAdded(draft);
        if (made2)
        {
            grid->editModel()->setData(grid->editModel()->index(draft, form.column("B")), "55", Qt::EditRole);
            said();
            data->save();
            wait(800);
            waitQuiet(15);
            first = said();
            // the row as it stands in the grid after the Post, without Refresh
            grid->editModel()->setData(grid->editModel()->index(draft, form.column("NOTE")), "y", Qt::EditRole);
            data->save();
            wait(800);
            waitQuiet(15);
            second = said();
        }
    }
    if (grid->editModel() && grid->editModel()->changed())
    {
        data->cancelEdit();
        waitQuiet(15);
    }
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString after = otherSession(holds);
    const bool good = made2 && first.contains("1 added") && !first.contains("not found again") && second.contains("1 updated") && after == "1/5/x 1/55/y";
    step(name, good, good ? "the table holds " + after
         : QString("a copy in the grid %1, the Post said [%2], the change said [%3], the table holds [%4]").arg(made2).arg(first.left(200), second.left(160), after));
    otherSession("drop table " + table);
}

// (Oracle finds a row by its address, which is exact and names one row)
void toSmokeTest::duplicateSourceTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_dup_source" : "TORA_DUP_SOURCE";
    const QString child = m_pg ? "tora_dup_source_c" : QString();
    m_doing = "duplicate, the row copied " + table;
    const QString name = "Data tab: the row a copy is made from is found the way a row to be changed is: a key TOra does not read exactly, or two "
                         "rows under one key, make no copy, and the window says why";
    const auto said = [&]()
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
    const QString holds = m_pg ? "select coalesce(string_agg(note, ' ' order by note), 'none') from " + table
                          : "select coalesce(group_concat(note order by note separator ' '), 'none') from " + table;
    QStringList wrong, did;
    // the row with this note is copied with the button, the copy is given this key, if any, and posted: what the window said
    const auto copy = [&](const QString &what, const QString &note, const QString &key, const QString &expected, const QString &reason)
    {
        toResultTableData *data = nullptr;
        toResultTableViewEdit *grid = nullptr;
        browser->refresh();
        waitQuiet(15);
        if (!openData(browser, table, data, grid))
        {
            wrong << what + ": the Data tab did not open";
            return;
        }
        RecordForm form(data, grid);
        QAction *duplicate = form.act("Duplicate an existing record");
        if (!duplicate || !waitUntil([&] { return grid->editModel() && form.rowOf("NOTE", note) >= 0; }, 10))
        {
            wrong << what + ": the row is not in the grid";
            return;
        }
        const int source = form.rowOf("NOTE", note);
        grid->setCurrentIndex(grid->editModel()->index(source, form.column("K")));
        grid->selectRow(source);
        duplicate->trigger();
        wait(300);
        const int draft = grid->currentIndex().row();
        const bool made = draft != source && grid->editModel()->rowAdded(draft);
        if (made && !key.isEmpty())
            grid->editModel()->setData(grid->editModel()->index(draft, form.column("K")), key, Qt::EditRole);
        said();
        data->save();
        wait(800);
        waitQuiet(15);
        const QString line = said();
        const bool posted = data->hasUncommitted();
        if (posted)
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        data->cancelEdit();
        waitQuiet(15);
        const QString after = otherSession(holds);
        if (!made || posted || after != expected || !line.contains("was not made") || !line.contains(reason))
            wrong << QString("%1: a copy in the grid %2, posted %3, said [%4], the table holds [%5]").arg(what).arg(made).arg(posted).arg(line.left(260), after);
        else
            did << what;
    };
    // 1. two rows that differ in a digit the grid is not given (PostgreSQL gives every digit)
    if (!child.isEmpty())
        otherSession("drop table " + child);
    otherSession("drop table " + table);
    QString made;
    if (!m_pg)
    {
        made = otherSession("create table " + table + " (k float primary key, note varchar(20))");
        otherChange("insert into " + table + " values (0.25, 'first')");
        otherChange("insert into " + table + " values (0.25000003, 'second')");
        if (made.startsWith("error") || otherSession(holds) != "first second")
            wrong << "a key that is a FLOAT: the table was not made: " + made.left(120);
        else
            copy("a key that is a FLOAT", "second", "0.5", "first second", "does not tell that row from every other");
        otherSession("drop table " + table);
    }
    // 2. a table with a child table, the same key in each; the key is counted, so the database would take both copies
    if (m_pg)
    {
        made = otherSession("create table " + table + " (k serial primary key, note varchar(20))");
        const QString under = otherSession("create table " + child + " () inherits (" + table + ")");
        otherChange("insert into " + table + " (note) values ('above')");
        otherChange("insert into " + child + " values (1, 'below')");
        if (made.startsWith("error") || under.startsWith("error") || otherSession(holds) != "above below")
            wrong << "a child table: the tables were not made: " + made.left(100) + " " + under.left(100);
        else
            copy("a child table with a row of the same key", "above", QString(), "above below", "2 rows have it");
        otherSession("drop table " + child);
        otherSession("drop table " + table);
    }
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
}

void toSmokeTest::duplicateStoredTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_dup_stored" : "TORA_DUP_STORED";
    m_doing = "duplicate a stored row " + table;
    otherSession("drop table " + table);
    QString made, holds;
    if (m_oracle)
    {
        made = otherSession("create table " + table + " (ID number primary key, NAME varchar2(20), HID number invisible, BYTES blob, NOTE varchar2(20))");
        otherSession("declare b blob; begin insert into " + table + " (ID, NAME, HID, BYTES, NOTE) values (1, 'one', 7, empty_blob(), 'n') "
                     "returning BYTES into b; for i in 1..3 loop dbms_lob.writeappend(b, 2000, utl_raw.copies(hextoraw('AB'), 2000)); end loop; "
                     "commit; end;");
        holds = "select listagg(ID || '=' || NAME || '/' || HID || '/' || dbms_lob.getlength(BYTES) || '/' || NOTE, ' ') within group (order by ID) from "
                + table;
    }
    else if (m_pg)
    {
        made = otherSession("create table " + table + " (id int primary key, name varchar(20), bytes bytea, r real, note varchar(20))");
        otherChange("insert into " + table + " values (1, 'one', decode(repeat('ab', 6000), 'hex'), 1.23456789, 'n')");
        holds = "select string_agg(id || '=' || name || '/' || length(bytes) || '/' || (r = (select r from " + table + " where id = 1))::text "
                "|| '/' || note, ' ' order by id) from " + table;
    }
    else
    {
        made = otherSession("create table " + table + " (id int primary key, name varchar(20), hid int invisible, bytes blob, r float, note varchar(20))");
        otherChange("insert into " + table + " (id, name, hid, bytes, r, note) values (1, 'one', 7, unhex(repeat('AB', 6000)), 1.23456789, 'n')");
        holds = "select group_concat(concat(id, '=', name, '/', hid, '/', length(bytes), '/', r = (select r from " + table + " x where x.id = 1), "
                "'/', note) order by id separator ' ') from " + table;
    }
    // a row as the step expects it: its key, its name and its note; the rest is the source's
    const auto row = [&](const QString &id, const QString &name, const QString &note)
    {
        return id + "=" + name + (m_oracle ? "/7/6000/" : m_pg ? "/6000/true/" : "/7/6000/1/") + note;
    };
    const QString name = "Data tab: Duplicate of a row the table holds is made by the database: a column the grid does not show, bytes longer than "
                         "a literal and a number the grid shows shortened are in the copy; without Check Changes the source is read when the copy is posted, a cell typed "
                         "into the copy is stored as typed, a source that is gone stores nothing, the copy of a new row nobody typed into is not sent, a copy still in edit is posted before it is "
                         "copied, and a typed cell whose column is gone makes no copy";
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (made.startsWith("error") || !openData(browser, table, data, grid))
    {
        step(name, false, "the table was not made or its Data tab did not open: " + made.left(120));
        otherSession("drop table " + table);
        return;
    }
    const auto said = [&]()
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    QStringList wrong;
    // the row with this key is copied; the copy gets its own key and what else is typed, and is posted
    const auto copy = [&](const QString &id, const QString &as, const QString &note, const QString &meanwhile)
    {
        RecordForm form(data, grid);
        if (!waitUntil([&] { return grid->editModel() && form.rowOf("ID", id) >= 0; }, 10))
            return QString("the row %1 is not in the grid").arg(id);
        grid->setCurrentIndex(grid->editModel()->index(form.rowOf("ID", id), form.column("ID")));
        grid->duplicateRecord();
        wait(300);
        const int draft = grid->currentIndex().row();
        if (form.rowOf("ID", id) == draft || !grid->editModel()->rowAdded(draft))
            return QString("no copy of the row %1 was made: %2").arg(id, said().left(120));
        grid->editModel()->setData(grid->editModel()->index(draft, form.column("ID")), as, Qt::EditRole);
        if (!note.isEmpty())
            grid->editModel()->setData(grid->editModel()->index(draft, form.column("NOTE")), note, Qt::EditRole);
        // (a change of the table is no part of a block on Oracle)
        if (meanwhile.startsWith("alter"))
            otherSession(meanwhile);
        else if (!meanwhile.isEmpty())
            otherChange(meanwhile);
        said();
        data->save();
        wait(800);
        waitQuiet(15);
        const QString line = said();
        if (grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        return line;
    };
    // 1. the copy holds what the row holds
    const QString first = copy("1", "2", QString(), QString());
    QString after = otherSession(holds);
    if (!first.contains("1 added") || !first.contains("Duplicated the row with") || after != row("1", "one", "n") + " " + row("2", "one", "n"))
        wrong << QString("a copy: said [%1], the table holds [%2]").arg(first.left(150), after);
    // 2. a cell typed into the copy, and the source changed by somebody before the copy is posted
    // (Check Changes off: with it no copy is made of such a row, which has a step of its own)
    QCheckBox *mark = data->findChild<QCheckBox*>("dataChangeMark");
    if (mark)
        mark->setChecked(false);
    const QString second = copy("1", "3", "typed", "update " + table + " set NAME = 'uno' where ID = 1");
    if (mark)
        mark->setChecked(true);
    after = otherSession(holds);
    if (!second.contains("1 added") || after != row("1", "uno", "n") + " " + row("2", "one", "n") + " " + row("3", "uno", "typed"))
        wrong << QString("a copy with a cell typed, its source changed meanwhile: said [%1], the table holds [%2]").arg(second.left(150), after);
    // 3. the source is gone when the copy is posted
    const QString third = copy("2", "4", QString(), "delete from " + table + " where ID = 2");
    after = otherSession(holds);
    if (third.contains("1 added") || !third.contains("no longer in the table") || after != row("1", "uno", "n") + " " + row("3", "uno", "typed"))
        wrong << QString("a copy whose source was deleted meanwhile: said [%1], the table holds [%2]").arg(third.left(150), after);
    // 4. a new row nobody typed into, copied: neither is sent
    {
        if (QAction *refresh = RecordForm(data, grid).act("Refresh data"))
            refresh->trigger();
        wait(800);
        waitQuiet(15);
        RecordForm form(data, grid);
        waitUntil([&] { return grid->editModel() && form.rowOf("ID", "1") >= 0; }, 10);
        grid->setCurrentIndex(grid->editModel()->index(form.rowOf("ID", "1"), form.column("NAME")));
        grid->addRecord();
        wait(300);
        grid->selectRow(grid->currentIndex().row());
        grid->duplicateRecord();
        wait(300);
        const int rows = grid->editModel()->rowCount();
        const bool waits = grid->editModel()->changed();
        said();
        data->save();
        wait(800);
        waitQuiet(15);
        const QString line = said();
        const bool posted = data->hasUncommitted();
        if (posted)
            data->rollbackPosted();
        waitQuiet(15);
        after = otherSession(holds);
        if (waits || posted || line.contains("added") || after != row("1", "uno", "n") + " " + row("3", "uno", "typed"))
            wrong << QString("the copy of an empty new row: %1 rows in the grid, something to post %2, posted %3, said [%4], the table holds [%5]")
                     .arg(rows).arg(waits).arg(posted).arg(line.left(120), after);
    }
    // 5. a copy that is still in edit, copied with the button: it is posted first, and both are copies of a row the table holds
    {
        data->cancelEdit();
        if (QAction *refresh = RecordForm(data, grid).act("Refresh data"))
            refresh->trigger();
        wait(800);
        waitQuiet(15);
        RecordForm form(data, grid);
        QAction *duplicate = form.act("Duplicate an existing record");
        waitUntil([&] { return grid->editModel() && form.rowOf("ID", "1") >= 0; }, 10);
        grid->setCurrentIndex(grid->editModel()->index(form.rowOf("ID", "1"), form.column("ID")));
        grid->selectRow(grid->currentIndex().row());
        if (duplicate)
            duplicate->trigger();
        wait(300);
        const int one = grid->currentIndex().row();
        grid->editModel()->setData(grid->editModel()->index(one, form.column("ID")), "5", Qt::EditRole);
        grid->selectRow(one);
        said();
        if (duplicate)
            duplicate->trigger();
        wait(800);
        waitQuiet(15);
        const QString between = said();
        const int two = grid->currentIndex().row();
        const bool firstIn = !grid->editModel()->rowAdded(one), secondNew = two != one && grid->editModel()->rowAdded(two);
        grid->editModel()->setData(grid->editModel()->index(two, form.column("ID")), "6", Qt::EditRole);
        grid->editModel()->setData(grid->editModel()->index(two, form.column("NOTE")), "second", Qt::EditRole);
        data->save();
        wait(800);
        waitQuiet(15);
        const QString line = said();
        if (grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        after = otherSession(holds);
        if (!duplicate || !firstIn || !secondNew || !between.contains("1 added") || !line.contains("1 added")
                || after != row("1", "uno", "n") + " " + row("3", "uno", "typed") + " " + row("5", "uno", "n") + " " + row("6", "uno", "second"))
            wrong << QString("the copy of a copy still in edit: the first posted before it was copied %1 [%2], the second a new row of its own %3, "
                             "said [%4], the table holds [%5]").arg(firstIn).arg(between.left(120)).arg(secondNew).arg(line.left(120), after);
    }
    // 6. the grid asked for the copy of a copy that is not posted: it has the first one's source, and is no row nobody typed into
    {
        if (QAction *refresh = RecordForm(data, grid).act("Refresh data"))
            refresh->trigger();
        wait(800);
        waitQuiet(15);
        RecordForm form(data, grid);
        waitUntil([&] { return grid->editModel() && form.rowOf("ID", "1") >= 0; }, 10);
        const int source = form.rowOf("ID", "1");
        toResultModelEdit *model = grid->editModel();
        const int one = model ? model->addRow(model->index(source, form.column("ID")), true) : -1;
        const int two = one >= 0 ? model->addRow(model->index(one, form.column("ID")), true) : -1;
        const bool known = two >= 0 && !model->rowUntouched(two);
        data->cancelEdit();
        waitQuiet(15);
        if (!known)
            wrong << QString("the copy of a copy, asked of the grid: rows %1 and %2, counted as a row nobody typed into").arg(one).arg(two);
    }
    // 7. the column a value was typed into is given another name before the copy is posted
    {
        const QString before = otherSession(holds);
        const QString renamed = copy("1", "7", "mine", "alter table " + table + " rename column NOTE to REMARK");
        const QString back = otherSession("alter table " + table + " rename column REMARK to NOTE");
        after = otherSession(holds);
        if (renamed.contains("added") || !renamed.contains("has no column") || back.startsWith("error") || after != before)
            wrong << QString("a typed column renamed meanwhile: said [%1], the table holds [%2], renamed back [%3]").arg(renamed.left(200), after, back.left(80));
    }
    step(name, wrong.isEmpty(), wrong.isEmpty() ? "the table holds " + after : wrong.join(" | "));
    if (data->hasUncommitted())
        data->rollbackPosted();
    data->cancelEdit();
    waitQuiet(15);
    otherSession("drop table " + table);
}

void toSmokeTest::duplicateAsShownTest(toBrowser *browser)
{
    // Between Duplicate and Post somebody else changes the row the copy is
    // made from. With Check Changes the copy is the row as the copy shows
    // it, or it is not made. Judged by what another session finds.
    const QString table = m_pg ? "tora_dup_shown" : "TORA_DUP_SHOWN";
    const QString child = m_pg ? "tora_dup_shown_c" : QString();
    m_doing = "duplicate, the copy as it shows " + table;
    const QString name = "Data tab, Check Changes: a copy is made of the row as the copy shows it or not at all: a source somebody changed, or whose "
                         "key another row has now, makes no copy and the window names what differs; a source nobody touched is copied; switched "
                         "off, the copy has what the source holds when it is posted; PostgreSQL: a second row under the source's key by the "
                         "time the database copies stores no row";
    if (!child.isEmpty())
        otherSession("drop table " + child);
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + (m_oracle ? " (ID number primary key, NAME varchar2(20), NOTE varchar2(20))"
                                      : m_pg ? " (id serial primary key, name varchar(20), note varchar(20))"
                                             : " (id int primary key, name varchar(20), note varchar(20))"));
    const QString under = child.isEmpty() ? QString() : otherSession("create table " + child + " () inherits (" + table + ")");
    const QString holds = m_oracle ? "select listagg(ID || '=' || NAME || '/' || NOTE, ' ') within group (order by ID, NAME) from " + table
                          : m_pg ? "select string_agg(id || '=' || name || '/' || note, ' ' order by id, name) from " + table
                                 : "select group_concat(concat(id, '=', name, '/', note) order by id, name separator ' ') from " + table;
    const auto said = [&]()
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
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    if (made.startsWith("error") || under.startsWith("error"))
        wrong << "the tables were not made: " + made.left(100) + " " + under.left(100);
    // One case: the three rows, read by the grid; the row with this name is
    // copied and the copy given this key, if any; then what somebody else
    // commits, at once or when the copy's statement is reached; then Post
    // and Commit. An empty "says": the copy is stored.
    const auto copy = [&](const QString &what, bool check, const QString &from, const QString &key, const QStringList &meanwhile,
                          const QString &atCopy, const QString &expected, const QString &says)
    {
        otherChange("delete from " + table);
        for (const char *row : { "1, 'one', 'n'", "2, 'two', 'n'", "3, 'three', 'n'" })
            otherChange("insert into " + table + " (id, name, note) values (" + row + ")");
        browser->refresh();
        waitQuiet(15);
        if (!openData(browser, table, data, grid))
        {
            wrong << what + ": the Data tab did not open";
            return;
        }
        RecordForm form(data, grid);
        QCheckBox *mark = data->findChild<QCheckBox*>("dataChangeMark");
        QAction *duplicate = form.act("Duplicate an existing record");
        if (QAction *refresh = form.act("Refresh data"))
            refresh->trigger();
        wait(1200);
        waitQuiet(15);
        if (!mark || mark->isHidden() || !duplicate || form.rowOf("NAME", from) < 0)
        {
            wrong << what + ": no Check Changes, no Duplicate or the row is not in the grid";
            return;
        }
        mark->setChecked(check);
        const int source = form.rowOf("NAME", from);
        grid->setCurrentIndex(grid->editModel()->index(source, form.column("NAME")));
        grid->selectRow(source);
        duplicate->trigger();
        wait(300);
        const int draft = grid->currentIndex().row();
        if (draft == source || !grid->editModel()->rowAdded(draft))
        {
            wrong << what + ": no copy in the grid: " + said().left(120);
            mark->setChecked(true);
            return;
        }
        if (!key.isEmpty())
            grid->editModel()->setData(grid->editModel()->index(draft, form.column("ID")), key, Qt::EditRole);
        for (const QString &each : meanwhile)
            otherChange(each);
        said();
        // (the statement that makes the copy waits in its thread until the other session has committed)
        QTimer during;
        bool reached = atCopy.isEmpty();
        if (!atCopy.isEmpty())
        {
            toTestBarrier::arm("post.copy");
            connect(&during, &QTimer::timeout, m_window, [&]
            {
                if (reached || !toTestBarrier::reached("post.copy"))
                    return;
                reached = true;
                otherChange(atCopy);
                toTestBarrier::open("post.copy");
            });
            during.start(20);
        }
        data->save();
        wait(800);
        waitQuiet(15);
        during.stop();
        if (!atCopy.isEmpty())
            toTestBarrier::open("post.copy");
        const QString line = said();
        if (grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString after = otherSession(holds);
        // (the columns are named as the database has them)
        const bool told = says.isEmpty() ? line.contains("1 added")
                          : !line.contains("added") && line.contains("was not made") && line.contains(says, Qt::CaseInsensitive);
        if (!reached || !told || after != expected)
            wrong << QString("%1: said [%2], the table holds [%3] (wanted [%4])%5")
                     .arg(what, line.left(230), after, expected, reached ? QString() : QString(", the copy never came to its statement"));
        said();
        mark->setChecked(true);
    };
    if (wrong.isEmpty())
    {
        const QString two = " 2=two/n 3=three/n";
        const QStringList uno { "update " + table + " set NAME = 'uno' where ID = 1" };
        copy("a source nobody touched", true, "one", "9", {}, QString(), "1=one/n" + two + " 9=one/n", QString());
        copy("a source somebody changed", true, "one", "9", uno, QString(), "1=uno/n" + two, "since it was duplicated (NAME)");
        copy("a source somebody changed, Check Changes off", false, "one", "9", uno, QString(), "1=uno/n" + two + " 9=uno/n", QString());
        // (Oracle finds the source by its address, which no other row has got)
        copy("the source deleted and its key given to another row", true, "one", "9",
             { "delete from " + table + " where ID = 1", "update " + table + " set ID = 1 where ID = 3" }, QString(), "1=three/n 2=two/n",
             m_oracle ? QString("no longer in the table") : QString("since it was duplicated (NAME)"));
        // the key is counted by the database, so it would store both rows
        if (m_pg)
            copy("a row of the child table under the source's key by the time of the copy", true, "one", QString(),
                 { "select setval(pg_get_serial_sequence('" + table + "', 'id'), 100)" },
                 "insert into " + child + " (id, name, note) values (1, 'below', 'c')", "1=below/c 1=one/n" + two, "rows had its key");
    }
    step(name, wrong.isEmpty(), wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (data)
        data->cancelEdit();
    waitQuiet(15);
    if (!child.isEmpty())
        otherSession("drop table " + child);
    otherSession("drop table " + table);
}

// PostgreSQL: a row of a child table gets the key of the row that is being
// changed or deleted, after that row was locked and counted. The write by
// the key would meet both rows, the one nobody saw among them.
void toSmokeTest::keyMeetsTwoRowsTest(toBrowser *browser)
{
    if (!m_pg)
        return;
    const QString table = "tora_two_rows", child = "tora_two_rows_c";
    m_doing = "a write by the key meets two rows " + table;
    const QString name = "Data tab, PostgreSQL: a change or a delete whose key two rows have by the time the database writes is not made, "
                         "the window says so, neither row is touched and what was posted before it is committed; so with a change of the "
                         "key on a table with a rule";
    otherSession("drop table " + child);
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + " (id int primary key, name varchar(20), note varchar(20))");
    const QString under = otherSession("create table " + child + " () inherits (" + table + ")");
    const QString holds = "select string_agg(id || '=' || name || '/' || note, ' ' order by id, name) from " + table;
    const auto said = [&]()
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
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    if (made.startsWith("error") || under.startsWith("error"))
        wrong << "the tables were not made: " + made.left(100) + " " + under.left(100);
    // One case: row 3 is changed and posted first. Then row 1 is changed or
    // deleted, and when its statement is reached somebody else commits a row
    // of the child table under the key 1. Then Commit.
    const auto meets = [&](const QString &what, bool remove, const char *point, const QString &says, const QString &column = "NAME",
                           const QString &value = "mine", bool rule = false)
    {
        // (a rule with a condition, never met here: the table takes no RETURNING then and is sent the plain statement)
        otherSession("drop rule if exists tora_two_rows_r on " + table);
        if (rule && otherSession("create rule tora_two_rows_r as on update to " + table + " where new.id < 0 do instead nothing").startsWith("error"))
        {
            wrong << what + ": the rule was not made";
            return;
        }
        const auto unruled = qScopeGuard([&] { otherSession("drop rule if exists tora_two_rows_r on " + table); });
        otherChange("delete from " + table);
        for (const char *row : { "1, 'one', 'n'", "2, 'two', 'n'", "3, 'three', 'n'" })
            otherChange("insert into " + table + " (id, name, note) values (" + row + ")");
        browser->refresh();
        waitQuiet(15);
        if (!openData(browser, table, data, grid))
        {
            wrong << what + ": the Data tab did not open";
            return;
        }
        RecordForm form(data, grid);
        QAction *del = form.act("Delete current record");
        if (QAction *refresh = form.act("Refresh data"))
            refresh->trigger();
        wait(1200);
        waitQuiet(15);
        if (!del || form.rowOf("NAME", "one") < 0 || form.rowOf("NAME", "three") < 0)
        {
            wrong << what + ": no Delete or the rows are not in the grid";
            return;
        }
        grid->editModel()->setData(grid->editModel()->index(form.rowOf("NAME", "three"), form.column("NAME")), "tres", Qt::EditRole);
        data->save();
        wait(800);
        waitQuiet(15);
        const bool before = data->hasUncommitted() && !grid->editModel()->changed();
        said();
        const int row = form.rowOf("NAME", "one");
        grid->setCurrentIndex(grid->editModel()->index(row, form.column("NAME")));
        // (the statement waits in its thread until the other session has committed)
        QTimer during;
        bool reached = false;
        toTestBarrier::arm(point);
        connect(&during, &QTimer::timeout, m_window, [&]
        {
            if (reached || !toTestBarrier::reached(point))
                return;
            reached = true;
            otherChange("insert into " + child + " (id, name, note) values (1, 'below', 'c')");
            toTestBarrier::open(point);
        });
        during.start(20);
        // (Delete posts at once)
        if (remove)
        {
            grid->selectRow(row);
            del->trigger();
        }
        else
        {
            grid->editModel()->setData(grid->editModel()->index(row, form.column(column)), value, Qt::EditRole);
            data->save();
        }
        wait(800);
        waitQuiet(15);
        during.stop();
        toTestBarrier::open(point);
        const QString line = said();
        // (a refused delete leaves its row in the grid, a refused change stays in edit)
        const bool kept = remove ? form.rowOf("NAME", "one") >= 0 : grid->editModel()->changed();
        if (grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        const bool waits = data->hasUncommitted();
        if (waits)
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString after = otherSession(holds), expected = "1=below/c 1=one/n 2=two/n 3=tres/n";
        if (!before || !reached || !line.contains(says) || line.contains("updated") || line.contains("deleted,") || !kept || !waits || after != expected)
            wrong << QString("%1: the first post waited %2, the statement was reached %3, said [%4], the change kept %5, the first post still waits %6, "
                             "the table holds [%7] (wanted [%8])")
                     .arg(what).arg(before).arg(reached).arg(line.left(200)).arg(kept).arg(waits).arg(after, expected);
        said();
    };
    if (wrong.isEmpty())
    {
        meets("a change", false, "post.change", "2 rows had the row's key");
        meets("a delete", true, "post.delete", "2 rows had its key");
        // (after its write the old key has no row and the new one two: only the count of the write itself tells)
        meets("a change of the key, on a table with a rule", false, "post.change", "reports 2 rows", "ID", "7", true);
    }
    step(name, wrong.isEmpty(), wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (data)
        data->cancelEdit();
    waitQuiet(15);
    otherSession("drop table " + child);
    otherSession("drop table " + table);
}

// Delete and Duplicate act on the rows the user marked. The grid takes a
// current cell by itself when it gets the keyboard, which a press on any
// button of the bar gives it: that cell is nobody's choice.
void toSmokeTest::deleteUnchosenTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_del_none" : "TORA_DEL_NONE";
    m_doing = "delete with no row marked " + table;
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20))");
    for (int id = 1; id <= 4; ++id)
        otherChange(QString("insert into %1 (id, name) values (%2, 'name %2')").arg(table).arg(id));
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    const QString name = "Data tab: Delete and Duplicate with no row marked change nothing, whatever cell the grid made its current one: after the "
                         "rows were read, sorted another way or read again, and for the Delete key; Duplicate then posts no change that waits; a "
                         "marked row is deleted or copied as before";
    if (made.startsWith("error") || !openData(browser, table, data, grid))
    {
        step(name, false, "the table was not made or its Data tab did not open: " + made.left(120));
        otherSession("drop table " + table);
        return;
    }
    RecordForm form(data, grid);
    QAction *del = form.act("Delete current record"), *duplicate = form.act("Duplicate an existing record"), *refresh = form.act("Refresh data");
    QCheckBox *sorted = nullptr;
    for (QCheckBox *box : data->findChildren<QCheckBox*>())
        if (box->text().remove('&') == "Sort by PK")
            sorted = box;
    QCheckBox *readOnly = nullptr;
    for (QCheckBox *box : data->findChildren<QCheckBox*>())
        if (box->text().remove('&') == "Read Only")
            readOnly = box;
    QLineEdit *elsewhere = browser->findChild<QLineEdit*>("browserQuickFilter");
    QStringList wrong;
    if (!del || !duplicate || !refresh || !sorted || !elsewhere)
        wrong << "the buttons, the box or the field were not found";
    else
    {
        // a button of the bar, pressed with the mouse; one the bar keeps in
        // its menu, for want of room, by its action
        QStringList pressed;
        const auto press = [&](QAction *action)
        {
            QToolButton *shown = nullptr;
            for (QObject *each : action->associatedObjects())
                if (QToolButton *button = qobject_cast<QToolButton*>(each); button && button->isVisible() && !shown)
                    shown = button;
            // (one that something else lies over is not the one the mouse would meet)
            if (shown && shown->window()->childAt(shown->mapTo(shown->window(), shown->rect().center())) != shown)
                shown = nullptr;
            pressed << (!action->isEnabled() ? "off" : shown ? "mouse" : "action");
            if (shown)
                form.click(shown, shown->rect().center());
            else
                action->trigger();
            wait(500);
            waitQuiet(15);
        };
        // the keys of the grid's rows, the changes that wait in it, and whether a post waits for its commit
        const auto state = [&]()
        {
            QStringList ids;
            for (int row = 0; grid->editModel() && row < grid->editModel()->rowCount(); ++row)
                ids << form.value(row, "id").toString();
            std::sort(ids.begin(), ids.end());
            return QString("%1; %2 waiting; posted %3").arg(ids.join(",")).arg(grid->editModel() ? grid->editModel()->changes().size() : -1)
                   .arg(data->hasUncommitted());
        };
        const QString untouched = "1,2,3,4; 0 waiting; posted 0", thirdGone = "1,2,4; 0 waiting; posted 1";
        const auto read = [&]()
        {
            waitQuiet(15);
            waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 4; }, 20);
            wait(300);
        };
        // the table as it was made, no row marked, the keyboard somewhere else
        const auto fresh = [&]()
        {
            if (grid->editModel() && grid->editModel()->changed())
                if (QAction *cancel = form.act("Cancel edit"))
                    cancel->trigger();
            if (data->hasUncommitted())
            {
                data->rollbackPosted();
                waitUntil([&] { return !data->hasUncommitted(); }, 15);
            }
            read();
            grid->selectionModel()->clear();
            press(refresh);
            read();
            form.click(elsewhere);
        };
        const auto mark = [&](const QString &id)
        {
            const int row = form.rowOf("id", id);
            if (row < 0)
                return false;
            const QModelIndex cell = grid->editModel()->index(row, form.column("name"));
            grid->scrollTo(cell);
            QApplication::processEvents();
            form.click(grid->viewport(), grid->visualRect(cell).center());
            wait(200);
            return grid->selectionModel()->isSelected(cell);
        };
        // the rows just read, no row clicked
        fresh();
        press(del);
        if (state() != untouched)
            wrong << "Delete after the rows were read: " + state();
        fresh();
        press(duplicate);
        if (state() != untouched)
            wrong << "Duplicate after the rows were read: " + state();
        // a row marked, then the rows sorted another way, or read again: the
        // marked row or none, never another one
        fresh();
        const bool marked = mark("3");
        sorted->click();
        read();
        form.click(elsewhere);
        press(del);
        if (!marked || (state() != untouched && state() != thirdGone))
            wrong << QString("Delete after row 3 was marked (%1) and the order changed: %2").arg(marked).arg(state());
        fresh();
        sorted->click();
        read();
        fresh();
        const bool again = mark("3");
        press(refresh);
        read();
        form.click(elsewhere);
        press(del);
        if (!again || (state() != untouched && state() != thirdGone))
            wrong << QString("Delete after row 3 was marked (%1) and Refresh: %2").arg(again).arg(state());
        // the Delete key, with the keyboard in the grid and no row marked: no question, nothing goes
        {
            QStringList asked;
            const QScopedValueRollback<bool> own(m_answersOwn, true);
            QTimer answers;
            answers.setInterval(100);
            connect(&answers, &QTimer::timeout, this, [&]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && !box->property("asksSeen").toBool())
                    {
                        box->setProperty("asksSeen", true);
                        asked << box->text();
                        for (QAbstractButton *button : box->buttons())
                            if (button->text().remove('&') == "Yes")
                                return button->click();
                    }
            });
            fresh();
            answers.start();
            grid->setFocus(Qt::TabFocusReason);
            QApplication::processEvents();
            form.key(Qt::Key_Delete);
            wait(1500);
            answers.stop();
            if (!asked.isEmpty() || state() != untouched)
                wrong << QString("the Delete key with no row marked: asked %1 times; %2").arg(asked.size()).arg(state());
        }
        // next door: a marked row is deleted, and posted, as before
        fresh();
        const bool third = mark("3");
        press(del);
        waitUntil([&] { return data->hasUncommitted(); }, 10);
        if (!third || state() != thirdGone)
            wrong << QString("Delete with row 3 marked (%1): %2").arg(third).arg(state());
        // a change that waits is not posted by a Duplicate that has no row to copy
        fresh();
        const int edited = form.rowOf("id", "2");
        const bool waits = edited >= 0 && grid->editModel()->setData(grid->editModel()->index(edited, form.column("name")), "changed", Qt::EditRole);
        grid->selectionModel()->clear();
        press(duplicate);
        if (!waits || state() != "1,2,3,4; 1 waiting; posted 0")
            wrong << QString("Duplicate with a change waiting and no row marked (%1): %2").arg(waits).arg(state());
        // and a marked row is copied
        fresh();
        const bool second = mark("2");
        press(duplicate);
        const int copy = grid->currentIndex().row();
        const QString copied = copy >= 0 && grid->editModel() && grid->editModel()->rowCount() == 5 ? form.value(copy, "name").toString() : QString("no new row");
        if (!second || copied != "name 2")
            wrong << QString("Duplicate with row 2 marked (%1): the new row holds [%2]").arg(second).arg(copied);
        if (grid->editModel() && grid->editModel()->changed())
            if (QAction *cancel = form.act("Cancel edit"))
                cancel->trigger();
        wait(300);
        // (a button that is switched off would make every case above pass)
        if (pressed.contains("off"))
            wrong << "a button was switched off: " + pressed.join(" ");
        if (!wrong.isEmpty())
            wrong << QString("pressed: %1; Read Only %2").arg(pressed.join(" ")).arg(readOnly && readOnly->isChecked());
    }
    step(name, wrong.isEmpty(), wrong.join(" || "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (grid)
        grid->revertChanges();
    wait(300);
    otherSession("drop table " + table);
}

// A page of the object the browser shows, by the words on its tab
void toSmokeTest::browserPage(toBrowser *browser, const QString &text)
{
    for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
        for (int i = 0; i < tabs->count() && tabs->isVisible(); ++i)
            if (tabs->tabText(i).remove('&') == text)
                tabs->setCurrentIndex(i);
    wait(300);
    waitQuiet(15);
}

// An object picked in the browser's list, whatever the browser makes of it
bool toSmokeTest::browserPick(toBrowser *browser, const QString &object)
{
    for (QTableView *view : browser->findChildren<QTableView*>())
        if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view))
            for (int row = 0; row < view->model()->rowCount(); ++row)
                if (!view->isRowHidden(row) && view->model()->index(row, 1).data().toString() == object)
                {
                    view->setCurrentIndex(view->model()->index(row, 1));
                    view->selectRow(row);
                    wait(300);
                    waitQuiet(15);
                    return true;
                }
    return false;
}

// The browser's title and list name a table: its Data page shows and changes
// that one, whichever page was in front when it was picked.
void toSmokeTest::pageOfTableTest(toBrowser *browser)
{
    const QString a = m_pg ? "tora_page_a" : "TORA_PAGE_A", b = m_pg ? "tora_page_b" : "TORA_PAGE_B";
    m_doing = "the Data page of the table picked";
    const QString name = "Schema Browser: a table picked on another page after its Data page had moved on to a second one is the table the Data page shows, "
                         "and an edit there goes into it";
    for (const QString &table : { a, b })
    {
        otherSession("drop table " + table);
        otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20))");
        otherChange("insert into " + table + " (id, name) values (1, 'of " + table.right(1).toLower() + "')");
    }
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, a, data, grid))
    {
        step(name, false, "the Data page of the first table did not open");
        return;
    }
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->setText(a.left(a.size() - 1));
    wait(400);
    waitQuiet(15);
    RecordForm form(data, grid);
    const auto shown = [&]()
    {
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 1; }, 15);
        return grid->editModel() && grid->editModel()->rowCount() ? form.value(0, "name").toString() : QString("(no row)");
    };
    browserPage(browser, "Columns");
    const bool one = browserPick(browser, a);
    browserPage(browser, "Data");
    const QString first = shown();
    const bool two = browserPick(browser, b);
    const QString second = shown();
    browserPage(browser, "Columns");
    const bool three = browserPick(browser, a);
    browserPage(browser, "Data");
    const QString third = shown(), title = browser->windowTitle();
    // the edit goes where the title says
    bool posted = false;
    if (grid->editModel() && grid->editModel()->rowCount() == 1)
    {
        grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), "changed", Qt::EditRole);
        posted = data->maybeSave();
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
    }
    const QString inA = otherSession("select name from " + a), inB = otherSession("select name from " + b);
    step(name, one && two && three && first == "of a" && second == "of b" && third == "of a" && title.endsWith(a) && posted && inA == "changed" && inB == "of b",
         QString("picked %1 %2 %3; the Data page showed [%4], then [%5], then [%6] under the title [%7]; after an edit (posted %8) the first table holds [%9], "
                 "the second [%10]").arg(one).arg(two).arg(three).arg(first, second, third, title).arg(posted).arg(inA, inB));
    if (data->hasUncommitted())
        data->rollbackPosted();
    grid->revertChanges();

    // the tool's connection is chosen anew: what its pages showed was the one before
    otherChange("update " + a + " set name = 'read anew'");
    browser->changeConnection();
    wait(500);
    waitQuiet(15);
    browserPage(browser, "Columns");
    const bool again = browserPick(browser, a);
    browserPage(browser, "Data");
    const QString fourth = shown();
    step("Schema Browser: after the tool's connection was changed the Data page is read from the new one", again && fourth == "read anew",
         QString("the table of the same name picked: %1; the Data page showed [%2]").arg(again).arg(fourth));
    wait(300);
    otherSession("drop table " + a);
    otherSession("drop table " + b);
}

// A row of the left column is an object of the schema it was listed for: what
// is opened from it is that one, also where the login's own schema has one of
// the same name.
void toSmokeTest::leftColumnSchemaTest()
{
    m_doing = "the left column, an object of another schema";
    const QString name = "Left column: Open in Schema Browser opens the table of the schema its row was listed for, not the one of that name in the login's own, "
                         "and an edit there goes into it";
    const QString codeName = "Left column: Open in PL/SQL Editor opens the routine of the schema its row was listed for, not the one of that name in the login's own";
    const QString rowName = "Left column: the row of a connection whose tab is not in front does not name the schema of the tab that is";
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!sheet && tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    toResultSchema *box = sheet ? sheet->findChild<toResultSchema*>() : nullptr;
    QComboBox *bar = m_window->findChild<QComboBox*>("mainSchemaBox");
    // (those of the looks and layouts before are deleted later, not while the test's own loop runs)
    QTreeWidget *tree = nullptr;
    for (QTreeWidget *each : m_window->findChildren<QTreeWidget*>("flowConnectionsTree"))
        if (each->isVisible())
            tree = each;
    if (!sheet || !box || !bar || !tree)
    {
        step(name, false, QString("an SQL Editor %1, its schema box %2, the left column %3").arg(sheet != nullptr).arg(box != nullptr).arg(tree != nullptr));
        return;
    }
    const QString own = sheet->schema();
    QString other = "tora_left_b", table = "tora_left_t";
    if (!m_pg)
    {
        // the login makes no schema there: a table of another one that it may read
        const QString found = otherSession(m_mysql
            ? "select min(concat(t.table_schema, '.', t.table_name)) from information_schema.tables t where t.table_type = 'BASE TABLE' "
              "and t.table_schema not in (database(), 'information_schema') and not exists (select 1 from information_schema.tables o "
              "where o.table_schema = database() and o.table_name = t.table_name)"
            : "select min(t.owner || '.' || t.table_name) keep (dense_rank first order by u.oracle_maintained) from all_tables t "
              "join all_users u on u.username = t.owner where t.owner not in ('SYS', user) and t.secondary = 'N' and t.nested = 'NO' "
              "and regexp_like(t.table_name, '^[A-Z][A-Z0-9_]*$') "
              "and not exists (select 1 from user_objects o where o.object_name = t.table_name)");
        other = found.section('.', 0, 0);
        table = found.section('.', 1);
    }
    else
    {
        otherSession("drop schema if exists tora_left_b cascade");
        otherSession("create schema tora_left_b");
        otherSession("create table tora_left_b." + table + " (id int primary key, name varchar(20))");
        otherChange("insert into tora_left_b." + table + " values (1, 'of the other')");
        otherSession("drop table if exists " + own + "." + table);
    }
    if (table.isEmpty())
    {
        step(name, true, "skipped: the login may read no table of another schema");
        return;
    }
    if (!m_pg)
        otherSession("create table " + table + " (tora_own int)");
    else
    {
        otherSession("create table " + own + "." + table + " (id int primary key, name varchar(20))");
        otherChange("insert into " + own + "." + table + " values (1, 'of the own')");
    }
    const auto gone = qScopeGuard([&]
    {
        otherSession("drop table " + own + "." + table);
        if (m_pg)
            otherSession("drop schema tora_left_b cascade");
    });
    // the user's choice in the box of the main toolbar, and the row the left column has for it then
    const auto listed = [&](const QString &schema, const QString &object) -> QTreeWidgetItem *
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        if (bar->findText(schema) < 0)
            box->toResultCombo::query(toSQL::string(toSQL::TOSQL_USERLIST, *m_connection) + "   ", toQueryParams());
        waitQuiet(15);
        const int at = bar->findText(schema);
        if (at < 0)
            return nullptr;
        bar->setCurrentIndex(at);
        emit bar->activated(at);
        emit bar->textActivated(schema);
        QTreeWidgetItem *row = nullptr;
        waitUntil([&]
        {
            row = nullptr;
            for (int i = 0; i < tree->topLevelItemCount(); ++i)
                if (tree->topLevelItem(i)->data(0, Qt::UserRole).toInt() == 1 && !tree->topLevelItem(i)->isExpanded())
                    tree->topLevelItem(i)->setExpanded(true);
            for (QTreeWidgetItem *each : tree->findItems(object, Qt::MatchExactly | Qt::MatchRecursive))
                if (each->parent() && each->parent()->parent() && each->parent()->parent()->toolTip(0).endsWith("Schema " + schema))
                    row = each;
            return row != nullptr;
        }, 60);
        return row;
    };
    QTreeWidgetItem *row = listed(other, table);
    if (!row)
        step(name, false, QString("%1.%2 did not come into the left column; its box shows [%3], the tab [%4]").arg(other, table, bar->currentText(), sheet->schema()));
    else
    {
        emit tree->itemActivated(row, 0);
        toBrowser *browser = qobject_cast<toBrowser*>(toWorkSpaceSingle::Instance().currentTool());
        waitUntil([&] { return browser && browser->windowTitle().endsWith(table); }, 15);
        waitQuiet(15);
        const QString shown = browser ? browser->schema() : QString("(no browser)"), title = browser ? browser->windowTitle() : QString();
        QString first, inOther, inOwn;
        bool ownColumns = false, posted = false;
        if (browser && !m_pg)
        {
            browserPage(browser, "Columns");
            waitQuiet(15);
            for (QTableView *view : browser->findChildren<QTableView*>())
                for (int at = 0; view->model() && at < view->model()->columnCount(); ++at)
                    if (view->model()->rowCount() && !view->model()->match(view->model()->index(0, at), Qt::DisplayRole, "tora_own", 1, Qt::MatchFixedString).isEmpty())
                        ownColumns = true;
        }
        else if (browser)
        {
            browserPage(browser, "Data");
            toResultTableData *data = nullptr;
            for (toResultTableData *each : browser->findChildren<toResultTableData*>())
                if (each->isVisible())
                    data = each;
            toResultTableViewEdit *grid = data ? data->findChild<toResultTableViewEdit*>() : nullptr;
            waitUntil([&] { return grid && grid->editModel() && grid->editModel()->rowCount() == 1; }, 15);
            if (grid && grid->editModel() && grid->editModel()->rowCount() == 1)
            {
                RecordForm form(data, grid);
                first = form.value(0, "name").toString();
                grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), "changed", Qt::EditRole);
                posted = data->maybeSave();
                if (data->hasUncommitted())
                    data->commitPosted();
                waitUntil([&] { return !data->hasUncommitted(); }, 15);
            }
            inOther = otherSession("select name from " + other + "." + table);
            inOwn = otherSession("select name from " + own + "." + table);
        }
        const bool right = shown == other && title.endsWith(table)
                           && (!m_pg ? !ownColumns : first == "of the other" && posted && inOther == "changed" && inOwn == "of the own");
        step(name, right, QString("the row of %1.%2: the browser is in [%3] under [%4]; %5").arg(other, table, shown, title,
             !m_pg ? QString("the own table's column shown: %1").arg(ownColumns)
             : QString("its row [%1], after an edit (posted %2) the other table holds [%3], the own [%4]").arg(first).arg(posted).arg(inOther, inOwn)));
        if (browser)
            toWorkSpaceSingle::Instance().closeToolWidget(browser);
        waitQuiet(15);
    }

    // a connection beside it: the schema of the tab in front is not its own
    toConnection *second = nullptr;
    QString why;
    try
    {
        toConnectionOptions same = m_connection->connectionOptions();
        same.schema = same.schema.isEmpty() ? own : QString();
        second = new toConnection(same);
        toConnectionRegistrySing::Instance().addConnection(second);
        second->setName("smoke beside");
    }
    catch (const QString &error)
    {
        why = error;
        second = nullptr;
    }
    if (second)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(1000);
        toConnectionRegistrySing::Instance().changeConnection(*second);
        wait(1500);
        QString front, beside;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->data(0, Qt::UserRole).toInt() == 1)
                (tree->topLevelItem(i)->text(0).contains("smoke beside") ? beside : front) = tree->topLevelItem(i)->toolTip(0).section("Schema ", -1);
        step(rowName, front == other && beside == own,
             QString("the tab in front is in %1, its connection's row says %2, the other one's %3 (it is in %4)").arg(sheet->schema(), front, beside, own));
        toConnectionRegistrySing::Instance().changeConnection(*m_connection);
        toConnectionRegistrySing::Instance().removeConnection(second);
        wait(500);
    }
    else
        step(rowName, false, "no second connection: " + why);

    if (m_oracle)
    {
        const QString found = otherSession("select min(s.owner || '.' || s.name) from all_source s where s.type in ('PROCEDURE', 'FUNCTION') and s.line = 1 "
                                           "and s.owner not in ('SYS', user) and regexp_like(s.name, '^[A-Z][A-Z0-9_]*$') "
                                           "and exists (select 1 from all_objects a where a.owner = s.owner and a.object_name = s.name and a.object_type = s.type) "
                                           "and not exists (select 1 from user_objects o where o.object_name = s.name)");
        const QString owner = found.section('.', 0, 0), routine = found.section('.', 1);
        if (routine.isEmpty())
            step(codeName, true, "skipped: the login sees no routine of another user");
        else
        {
            otherSession("create or replace procedure " + routine + " as begin null; end;");
            QTreeWidgetItem *code = listed(owner, routine);
            QMenu *rowMenu = nullptr;
            for (QMenu *menu : tree->findChildren<QMenu*>())
                if (menu->property("assistantMenu").isValid())
                    rowMenu = menu;
            QString tab = "(not opened)";
            if (code && rowMenu)
            {
                tree->setCurrentItem(code);
                emit rowMenu->aboutToShow();
                for (QAction *action : rowMenu->actions())
                    if (action->objectName() == "flowTreeLoad")
                    {
                        action->trigger();
                        break;
                    }
                waitQuiet(15);
                if (toPLSQL *editor = qobject_cast<toPLSQL*>(toWorkSpaceSingle::Instance().currentTool()))
                    if (toPLSQLWidget *open = editor->currentEditor())
                        tab = open->editor()->schema() + "." + open->editor()->object();
            }
            QStringList shows;
            for (int i = 0; !code && i < tree->topLevelItemCount(); ++i)
                for (int k = 0; k < tree->topLevelItem(i)->childCount(); ++k)
                    shows << tree->topLevelItem(i)->child(k)->text(0) + " " + tree->topLevelItem(i)->child(k)->text(1);
            step(codeName, tab == owner + "." + routine, QString("the row of %1.%2 (listed %3%4) opened [%5]").arg(owner, routine).arg(code != nullptr)
                 .arg(code ? QString() : "; there is " + shows.join(", ") + ", the box says " + bar->currentText(), tab));
            otherSession("drop procedure " + routine);
        }
    }
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    waitQuiet(15);
}

// The key of a table is asked for each time its rows are read: found by a key
// the table used to have, two rows were changed for one.
void toSmokeTest::keyChangedTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_key_moved" : "TORA_KEY_MOVED";
    m_doing = "Data tab, a table whose key has changed";
    const QString name = "Data tab: after another session has made the table's key wider, Refresh finds the rows by the new key: a change and a deletion take one row";
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    const QString holds = m_oracle ? "select listagg(id || kind || '=' || name, ' ') within group (order by id, kind) from " + table
                          : m_pg ? "select string_agg(id || kind || '=' || name, ' ' order by id, kind) from " + table
                                 : "select group_concat(concat(id, kind, '=', name) order by id, kind separator ' ') from " + table;
    QStringList wrong;
    for (const QString engine : m_mysql ? QStringList { "InnoDB", "MyISAM" } : QStringList { QString() })
    {
        otherSession("drop table " + table);
        otherSession("create table " + table + " (id int not null, kind char(1) not null, name varchar(20), constraint tora_key_moved_pk primary key (id))"
                     + (engine.isEmpty() ? QString() : " engine = " + engine));
        otherChange("insert into " + table + " values (1, 'a', 'one')");
        browser->refresh();
        waitQuiet(15);
        toResultTableData *data = nullptr;
        toResultTableViewEdit *grid = nullptr;
        if (!openData(browser, table, data, grid))
        {
            wrong << engine + ": the Data page did not open";
            continue;
        }
        RecordForm form(data, grid);
        otherSession(m_mysql ? "alter table " + table + " drop primary key, add primary key (id, kind)"
                     : "alter table " + table + " drop constraint tora_key_moved_pk");
        if (!m_mysql)
            otherSession("alter table " + table + " add constraint tora_key_moved_pk primary key (id, kind)");
        for (const QString kind : { "b", "c" })
            otherChange("insert into " + table + " values (1, '" + kind + "', 'one')");
        if (QAction *again = form.act("Refresh"))
            again->trigger();
        waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == 3; }, 15);
        const auto post = [&]()
        {
            data->maybeSave();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
        };
        const int keys = grid->editModel() ? int(grid->editModel()->getPriKeys().size()) : -1;
        int at = form.rowOf("kind", "b");
        if (at >= 0)
        {
            grid->editModel()->setData(grid->editModel()->index(at, form.column("name")), "two", Qt::EditRole);
            post();
        }
        const QString changed = otherSession(holds);
        at = form.rowOf("kind", "c");
        if (QAction *remove = form.act("Delete current record from table"); remove && at >= 0)
        {
            grid->setCurrentIndex(grid->editModel()->index(at, form.column("name")));
            grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect);
            remove->trigger();
            post();
        }
        const QString after = otherSession(holds);
        if (changed != "1a=one 1b=two 1c=one" || after != "1a=one 1b=two")
            wrong << QString("%1: %2 key columns; row b changed: [%3]; row c deleted: [%4]").arg(engine).arg(keys).arg(changed, after);
        if (data->hasUncommitted())
            data->rollbackPosted();
        grid->revertChanges();
    }
    step(name, wrong.isEmpty(), wrong.join(" | "));
    wait(300);
}

// Refresh is for all pages of the browser, not for the one in front alone: a
// page that kept its old rows deleted the row that has the old key by now.
void toSmokeTest::refreshAllPagesTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_refresh_pages" : "TORA_REFRESH_PAGES";
    m_doing = "Refresh with another page in front";
    const QString name = "Schema Browser: Refresh with another page or another kind of object in front: the Data page is read anew when it is shown, "
                         "and Delete there removes the row that stands there now";
    otherSession("drop table " + table);
    otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20))");
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    const QString holds = m_oracle ? "select listagg(id || '=' || name, ' ') within group (order by id) from " + table
                          : m_pg ? "select string_agg(id || '=' || name, ' ' order by id) from " + table
                                 : "select group_concat(concat(id, '=', name) order by id separator ' ') from " + table;
    const auto fill = [&](const QString &second)
    {
        otherChange("delete from " + table);
        otherChange("insert into " + table + " (id, name) values (1, 'one')");
        otherChange("insert into " + table + " (id, name) values (2, '" + second + "')");
    };
    fill("old");
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        step(name, false, "the Data page did not open");
        return;
    }
    RecordForm form(data, grid);
    QAction *remove = form.act("Delete current record from table");
    QStringList wrong;
    for (const bool otherKind : { false, true })
    {
        fill("old");
        browser->refresh();
        waitQuiet(15);
        browserPage(browser, "Data");
        const bool before = browserPick(browser, table) && waitUntil([&] { return form.rowOf("name", "old") >= 0; }, 15);
        if (otherKind)
            toAssistantGui::setControl(browser, "browserObjectType", "Views");
        else
            browserPage(browser, "Columns");
        wait(300);
        waitQuiet(15);
        // another session gives the key to another row, and the user refreshes
        fill("new");
        otherChange("insert into " + table + " (id, name) values (3, 'old')");
        browser->refresh();
        wait(300);
        waitQuiet(15);
        if (otherKind)
        {
            toAssistantGui::setControl(browser, "browserObjectType", "Tables");
            wait(300);
            waitQuiet(15);
        }
        const bool picked = browserPick(browser, table);
        browserPage(browser, "Data");
        waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == 3; }, 10);
        const int rows = grid->editModel() ? grid->editModel()->rowCount() : -1, at = form.rowOf("name", "old");
        if (at >= 0 && remove)
        {
            grid->setCurrentIndex(grid->editModel()->index(at, form.column("name")));
            grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect);
            remove->trigger();
            data->maybeSave();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
        }
        const QString after = otherSession(holds);
        if (!before || !picked || rows != 3 || after != "1=one 2=new")
            wrong << QString("%1 in front: opened %2, picked again %3, %4 rows shown, the row \"old\" deleted: the table holds [%5]")
                     .arg(otherKind ? "Views" : "Columns").arg(before).arg(picked).arg(rows).arg(after);
        if (data->hasUncommitted())
            data->rollbackPosted();
        grid->revertChanges();
    }
    step(name, wrong.isEmpty(), wrong.join(" | "));
    wait(300);
}

QString toSmokeTest::answered(QAction *action, const QString &button)
{
    QString asked;
    const QScopedValueRollback<bool> own(m_answersOwn, true);
    QTimer watch;
    connect(&watch, &QTimer::timeout, this, [&]
    {
        QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
        if (!box || !asked.isEmpty())
            return;
        asked = box->text().simplified();
        for (QAbstractButton *each : box->buttons())
            if (each->text().remove('&') == button)
                return each->click();
        box->reject();
    });
    watch.start(100);
    action->trigger();
    return asked;
}

// The main window's Commit and Rollback, with the work in a tab that is not
// in front: asked about first, and named by the table the rows were posted
// to. What the tab in front holds is ended without a question.
void toSmokeTest::endElsewhereTest(toBrowser *browser)
{
    const QString a = m_pg ? "tora_elsewhere_a" : "TORA_ELSEWHERE_A", b = m_pg ? "tora_elsewhere_b" : "TORA_ELSEWHERE_B";
    m_doing = "Commit and Rollback of the main window with another tab in front";
    const QString name = "Main window: Commit and Rollback ask before they end the work of a tab that is not in front, also of a single one, and name the table; "
                         "No leaves it; the work of the tab in front is ended without a question";
    for (const QString &table : { a, b })
    {
        otherSession("drop table " + table);
        otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20))");
        otherChange("insert into " + table + " (id, name) values (1, 'one')");
    }
    toToolWidget *other = nullptr;
    const auto gone = qScopeGuard([&]
    {
        otherSession("drop table " + a);
        otherSession("drop table " + b);
    });
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, a, data, grid))
    {
        step(name, false, "the Data tab did not open");
        return;
    }
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->setText(a.left(a.size() - 1));
    wait(400);
    waitQuiet(15);
    RecordForm form(data, grid);
    QAction *commit = toFileMenuSingle::Instance().commitAct, *rollback = toFileMenuSingle::Instance().rollbackAct;
    const auto stored = [&] { return otherSession("select name from " + a + " where id = 1"); };
    // a row of the first table posted, the second one picked
    const auto postAndLeave = [&](const QString &value)
    {
        browserPick(browser, a);
        waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == 1; }, 15);
        const bool typed = grid->editModel() && grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), value, Qt::EditRole);
        data->maybeSave();
        browserPick(browser, b);
        return typed && data->hasUncommitted();
    };
    QStringList wrong, did;
    const auto check = [&](bool good, const QString &what) { (good ? did : wrong) << what; };

    const bool one = postAndLeave("kept");
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!other && tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor" && tool->canHandle(*m_connection))
            other = tool->createWindow();
    waitQuiet(15);
    const bool lit = commit->isEnabled() && rollback->isEnabled();
    check(one && other && lit, QString("posted %1, a SQL Editor in front %2, Commit and Rollback lit %3").arg(one).arg(other != nullptr).arg(lit));
    // (a question is known by the table it names, in the case the database gives it)
    const auto end = [&](QAction *action, const QString &button, bool waits, const QString &holds)
    {
        const QString asked = answered(action, button);
        waitUntil([&] { return data->hasUncommitted() == waits; }, 10);
        wait(300);
        waitQuiet(15);
        const QString now = stored();
        check(asked.contains(a) && data->hasUncommitted() == waits && now == holds,
              QString("%1, %2: asked [%3], waits %4, stored [%5]").arg(action == commit ? "Commit" : "Rollback", button, asked, data->hasUncommitted() ? "1" : "0", now));
    };
    end(commit, "No", true, "one");
    end(rollback, "No", true, "one");
    end(commit, "Yes", false, "kept");
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    wait(300);
    const bool two = postAndLeave("dropped");
    check(two, QString("posted again %1").arg(two));
    if (other)
        toWorkSpaceSingle::Instance().setCurrentTool(other);
    wait(300);
    end(rollback, "Yes", false, "kept");
    // in front: ended as it is asked for
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    wait(300);
    const bool three = postAndLeave("in front");
    const QString asked = answered(commit, "No");
    waitUntil([&] { return !data->hasUncommitted(); }, 10);
    waitQuiet(15);
    const QString last = stored();
    check(three && asked.isEmpty() && last == "in front", QString("in front: posted %1, asked [%2], stored [%3]").arg(three).arg(asked, last));
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    if (data->hasUncommitted())
        data->rollbackPosted();
    if (other)
        toWorkSpaceSingle::Instance().closeToolWidget(other);
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    wait(300);
}

// Refresh in the menu of a result grid. In the SQL Editor it reads the last
// query again in the tab's own session; what was no query is not run a second
// time. On the Data tab it is the tab's own Refresh.
void toSmokeTest::gridRefreshTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_grid_refresh" : "TORA_GRID_REFRESH";
    m_doing = "Refresh in the menu of a result grid";
    const QString editorStep = "SQL Editor, the grid's Refresh: a query is read again in the tab's session, with what waits there; a TRUNCATE, an UPDATE and a block "
                               "are not run a second time",
                  dataStep = "Data tab, the grid's Refresh: what was posted and waits for Commit stays in sight";
    otherSession("drop table " + table);
    otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20), qty int)");
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    const auto fill = [&]
    {
        otherChange("delete from " + table);
        otherChange("insert into " + table + " (id, name, qty) values (1, 'one', 10)");
        otherChange("insert into " + table + " (id, name, qty) values (2, 'two', 20)");
    };
    fill();
    const auto refresh = [](QObject *grid)
    {
        for (QAction *action : grid->findChildren<QAction*>(QString(), Qt::FindDirectChildrenOnly))
            if (action->text().remove('&') == "Refresh")
            {
                action->trigger();
                return true;
            }
        return false;
    };
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!sheet && tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    toResultTableView *result = sheet ? sheet->findChild<toResultTableView*>("ResultTab") : nullptr;
    if (!result && sheet)
        for (toResultTableView *each : sheet->findChildren<toResultTableView*>())
            if (!result && !qobject_cast<toResultTableViewEdit*>(each) && each->isVisibleTo(sheet))
                result = each;
    QStringList wrong, did;
    const auto check = [&](bool good, const QString &what) { (good ? did : wrong) << what; };
    if (!sheet || !result)
        wrong << "no SQL Editor or no result grid";
    else
    {
        const auto execute = [&](const QString &sql)
        {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 3);
            QCoreApplication::processEvents();
            trigger(sheet, "Execute current statement");
            waitUntil([&] { return !sheet->working(); }, 20);
            wait(300);
            waitQuiet(15);
        };
        const auto again = [&]
        {
            const bool there = refresh(result);
            wait(500);
            waitUntil([&] { return !sheet->working(); }, 20);
            waitQuiet(15);
            return there;
        };
        const auto cell = [&](int row, int column)
        {
            const QAbstractItemModel *model = result->QTableView::model();
            return model ? model->index(row, column).data().toString() : QString("(no model)");
        };
        // the tab's own change is in the rows read again
        execute("update " + table + " set qty = 777 where id = 2");
        execute("select id, qty from " + table + " order by id");
        const QString first = cell(1, 2);
        const bool one = again();
        check(one && first == "777" && cell(1, 2) == "777", QString("a change that waits: the query shows %1, after Refresh %2").arg(first, cell(1, 2)));
        sheet->rollbackChanges();
        waitQuiet(15);
        // what was no query is not run again: the rows somebody stored since are there
        const QString add = "update " + table + " set qty = qty - 5 where id = 1";
        for (const QString &sql : { QString("truncate table " + table), add, m_oracle ? "begin " + add + "; commit; end;" : QString() })
        {
            if (sql.isEmpty())
                continue;
            fill();
            execute(sql);
            sheet->commitChanges();
            waitQuiet(15);
            fill();
            again();
            sheet->commitChanges();
            waitQuiet(15);
            const QString holds = otherSession("select count(*) from " + table), qty = otherSession("select qty from " + table + " where id = 1");
            check(holds == "2" && qty == "10", QString("%1, the rows stored anew, Refresh: %2 rows, the first has %3").arg(sql.left(30), holds, qty));
        }
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(300);
    }
    step(editorStep, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));

    fill();
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        step(dataStep, false, "the Data tab did not open");
        return;
    }
    RecordForm form(data, grid);
    const int two = form.rowOf("name", "two");
    const bool typed = two >= 0 && grid->editModel()->setData(grid->editModel()->index(two, form.column("name")), "posted", Qt::EditRole);
    const bool posted = data->maybeSave() && data->hasUncommitted();
    waitQuiet(15);
    refresh(grid);
    wait(500);
    waitQuiet(15);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2; }, 15);
    const bool shown = form.rowOf("name", "posted") >= 0, waits = data->hasUncommitted();
    step(dataStep, typed && posted && shown && waits, QString("typed %1, posted %2, shown after Refresh %3, waits %4").arg(typed).arg(posted).arg(shown).arg(waits));
    if (data->hasUncommitted())
        data->rollbackPosted();
    grid->revertChanges();
    grid->slotStop();
    wait(500);
}

// "Re-execute Last Statement": after a script that is the script's last one,
// and a statement with &name asks for its value again, as the saved one does.
void toSmokeTest::runAgainTest()
{
    const QString table = m_pg ? "tora_run_again" : "TORA_RUN_AGAIN";
    m_doing = "Re-execute Last Statement";
    const QString scriptStep = "SQL Editor: after a script Re-execute Last Statement runs the script's last statement, not the one run alone before it",
                  askStep = "SQL Editor: Re-execute Last Statement asks for &name again, and Save last SQL keeps the statement as it was written";
    otherSession("drop table " + table);
    otherSession("create table " + table + " (id int, name varchar(20))");
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!sheet && tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    if (!sheet)
    {
        step(scriptStep, false, "no SQL Editor");
        return;
    }
    const auto settle = [&]
    {
        waitUntil([&] { return !sheet->working(); }, 20);
        wait(300);
        waitQuiet(15);
    };
    const auto execute = [&](const QString &sql)
    {
        sheet->editor()->setText(sql);
        sheet->editor()->setCursorPosition(0, 3);
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        settle();
    };
    const auto commit = [&]
    {
        sheet->commitChanges();
        settle();
    };
    const auto insert = [&](int id) { return QString("insert into %1 (id, name) values (%2, 'n%2')").arg(table).arg(id); };
    execute("delete from " + table);
    commit();
    sheet->editor()->setText(insert(1) + ";\n" + insert(2) + ";\n" + insert(3) + ";\n");
    QMetaObject::invokeMethod(sheet, "slotExecuteAll");
    settle();
    commit();
    const QString count = "select count(*) from " + table, threes = count + " where id = 3";
    const QString before = otherSession(count);
    QMetaObject::invokeMethod(sheet, "slotReexecute");
    settle();
    commit();
    const QString after = otherSession(count), third = otherSession(threes);
    step(scriptStep, before == "3" && after == "4" && third == "2",
         QString("the script stored %1 rows; run again: %2 rows, %3 of them the last one's").arg(before, after, third));

    // (substitution variables are Oracle's)
    if (m_oracle)
    {
        int windows = 0;
        const auto answering = [&](const QString &value, const std::function<void()> &run)
        {
            const QScopedValueRollback<bool> own(m_answersOwn, true);
            QTimer hand;
            connect(&hand, &QTimer::timeout, this, [&]
            {
                QDialog *dialog = qobject_cast<QDialog*>(toQuestion::open());
                if (!dialog || dialog->objectName() != "substitutionDialog" || dialog->property("smokeAnswered").toBool())
                    return;
                dialog->setProperty("smokeAnswered", true);
                ++windows;
                for (QLineEdit *edit : dialog->findChildren<QLineEdit*>())
                    edit->setText(value);
                dialog->accept();
            });
            hand.start(100);
            run();
        };
        const QString sql = "update " + table + " set name = name || 'x' where id = &tora_id";
        answering("1", [&] { execute(sql); });
        answering("2", [&]
        {
            QMetaObject::invokeMethod(sheet, "slotReexecute");
            settle();
        });
        commit();
        const QString names = otherSession("select listagg(name, ' ') within group (order by id, name) from " + table + " where id < 3");
        QSettings settings;
        const QVariant saved = settings.value("toWorksheet/sql");
        QMetaObject::invokeMethod(sheet, "slotSaveLast");
        const QStringList now = QSettings().value("toWorksheet/sql").toStringList();
        const bool written = !now.isEmpty() && now.last().contains("&tora_id");
        saved.isValid() ? settings.setValue("toWorksheet/sql", saved) : settings.remove("toWorksheet/sql");
        step(askStep, windows == 2 && names == "n1x n2x" && written,
             QString("asked %1 times, the rows hold [%2], saved [%3]").arg(windows).arg(names, now.isEmpty() ? QString() : now.last()));
    }
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(300);
}

// NULL saved in the large editor of a new row is a value: the column's
// default does not take its place.
void toSmokeTest::nullInNewRowTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_null_new" : "TORA_NULL_NEW";
    m_doing = "NULL in the large editor of a new row";
    const QString name = "Data tab: NULL saved in the large editor of a new row is stored as NULL, not as the column's default";
    otherSession("drop table " + table);
    otherSession("create table " + table + " (id int primary key, qty int default 3, other int default 4)");
    otherChange("insert into " + table + " (id) values (1)");
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        step(name, false, "the Data tab did not open");
        return;
    }
    RecordForm form(data, grid);
    QAction *add = form.act("Add a new record");
    grid->setFocus();
    grid->setCurrentIndex(grid->editModel()->index(0, form.column("qty")));
    if (add)
        add->trigger();
    wait(300);
    const int row = grid->currentIndex().row();
    const bool added = row >= 0 && grid->editModel()->rowAdded(row) && grid->editModel()->setData(grid->editModel()->index(row, form.column("id")), "2", Qt::EditRole);
    if (added)
    {
        toModelEditor memo(grid, grid->editModel(), grid->editModel()->index(row, form.column("qty")), false, false);
        for (QAction *action : memo.findChildren<QAction*>())
            if (action->text() == "Save changes")
                action->trigger();
    }
    data->maybeSave();
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString holds = otherSession("select coalesce(qty, -1) * 10 + other from " + table + " where id = 2");
    // (-1 * 10 + 4: the NULL, and the default beside it)
    step(name, added && holds == "-6", QString("added %1, the row gives %2 (-6 is right, 34 is the default)").arg(added).arg(holds));
    if (data->hasUncommitted())
        data->rollbackPosted();
    grid->revertChanges();
    grid->slotStop();
    wait(500);
}

// The browser moves on when the Data page can: a row the database refuses, or
// one whose Post still waits, keeps the list, the title and the schema with it.
void toSmokeTest::pageStaysTest(toBrowser *browser)
{
    m_doing = "the browser asks the Data page before it moves";
    const QString a = m_pg ? "tora_stay_a" : "TORA_STAY_A", b = m_pg ? "tora_stay_b" : "TORA_STAY_B";
    const QString refusedStep = "Schema Browser: a value the database refuses keeps the list, the title and the Data page on its table; put right, the table picked next shows",
                  readStep = "Schema Browser: what is typed on the Data page is posted, not lost, when the list is read again or another kind of object is shown",
                  waitStep = "Schema Browser: a schema picked while a Post waits for another session leaves the browser and the Data page together";
    for (const QString &table : { a, b })
    {
        otherSession("drop table " + table);
        otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20) unique)");
        otherChange("insert into " + table + " (id, name) values (1, 'one')");
    }
    otherChange("insert into " + a + " (id, name) values (2, 'two')");
    const auto gone = qScopeGuard([&]
    {
        otherSession("drop table " + a);
        otherSession("drop table " + b);
    });
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    toResultSchema *box = browser->findChild<toResultSchema*>();
    QComboBox *bar = m_window->findChild<QComboBox*>("mainSchemaBox");
    if (!box || !bar || !openData(browser, a, data, grid))
    {
        step(refusedStep, false, "the Data page of the first table did not open");
        return;
    }
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->setText(a.left(a.size() - 1));
    wait(400);
    waitQuiet(15);
    RecordForm form(data, grid);
    const auto rowsAre = [&](int rows)
    {
        return waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == rows; }, 15);
    };
    // the row that holds one name is given another, and is left in edit
    const auto type = [&](const QString &from, const QString &to)
    {
        const int row = form.rowOf("name", from);
        return row >= 0 && grid->editModel()->setData(grid->editModel()->index(row, form.column("name")), to, Qt::EditRole);
    };
    const auto chosen = [&]()
    {
        for (QTableView *view : browser->findChildren<QTableView*>())
            if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view) && view->selectionModel()
                    && view->selectionModel()->hasSelection())
                if (const QString name = view->model()->index(view->selectionModel()->selectedIndexes().first().row(), 1).data().toString(); name == a || name == b)
                    return name;
        return QString("(nothing)");
    };
    const auto state = [&]()
    {
        return QString("list [%1], title [%2], %3 rows").arg(chosen(), browser->windowTitle().section(" - ", -1)).arg(grid->editModel() ? grid->editModel()->rowCount() : -1);
    };
    const auto stored = [&](const QString &table, int id) { return otherSession(QString("select name from %1 where id = %2").arg(table).arg(id)); };
    const auto commit = [&]()
    {
        if (data->hasPending())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
    };

    rowsAre(2);
    const bool typed = type("two", "one");
    const bool picked = browserPick(browser, b);
    const QString kept = state();
    const bool stays = chosen() == a && browser->windowTitle().endsWith(a) && rowsAre(2) && form.rowOf("name", "one") >= 0;
    const int still = grid->editModel() ? int(grid->editModel()->changes().size()) : -1;
    // put right in the cell it stands in, which is the row of id 2
    const int second = form.rowOf("id", "2");
    const bool righted = second >= 0 && grid->editModel()->setData(grid->editModel()->index(second, form.column("name")), "three", Qt::EditRole);
    browserPick(browser, b);
    const bool moved = rowsAre(1) && chosen() == b && browser->windowTitle().endsWith(b);
    const QString then = state();
    commit();
    const QString inA = stored(a, 2), inB = stored(b, 1);
    step(refusedStep, typed && picked && stays && still == 1 && righted && moved && inA == "three" && inB == "one",
         QString("typed %1, picked the other table: %2, %3 change(s) in edit; put right %4 and picked again: %5; the first table holds [%6], the other [%7]")
         .arg(typed).arg(kept).arg(still).arg(righted).arg(then, inA, inB));

    data->rollbackPosted();
    grid->revertChanges();
    browserPick(browser, a);
    rowsAre(2);
    const bool first = type("one", "read again");
    browser->refresh();
    wait(500);
    waitQuiet(15);
    const bool waits = data->hasUncommitted();
    commit();
    const QString afterRead = stored(a, 1);
    browserPick(browser, a);
    rowsAre(2);
    const bool next = type("read again", "left and back");
    toAssistantGui::setControl(browser, "browserObjectType", "Views");
    wait(300);
    waitQuiet(15);
    toAssistantGui::setControl(browser, "browserObjectType", "Tables");
    wait(500);
    waitQuiet(15);
    const bool waitsToo = data->hasUncommitted();
    commit();
    const QString afterKind = stored(a, 1);
    step(readStep, first && waits && afterRead == "read again" && next && waitsToo && afterKind == "left and back",
         QString("typed %1, Refresh of the browser: posted %2, stored [%3]; typed %4, Views and back: posted %5, stored [%6]")
         .arg(first).arg(waits).arg(afterRead).arg(next).arg(waitsToo).arg(afterKind));

    data->rollbackPosted();
    grid->revertChanges();
    // (whatever the step before left)
    otherChange("update " + a + " set name = 'left and back' where id = 1");
    browser->refresh();
    wait(300);
    waitQuiet(15);
    browserPick(browser, a);
    waitUntil([&] { return form.rowOf("name", "left and back") >= 0; }, 15);
    const QString schema = box->currentText();
    QString other;
    for (int i = 0; i < bar->count() && other.isEmpty(); ++i)
        if (bar->itemText(i) != schema)
            other = bar->itemText(i);
    QString seen, report;
    bool together = false;
    try
    {
        toConnectionSubLoan holder(*m_connection);
        {
            toQuery lock(holder, QString("update %1 set name = 'theirs' where id = 1").arg(a), toQueryParams());
            lock.eof();
        }
        const bool edited = type("left and back", "waited");
        bool posting = false, during = false;
        QTimer::singleShot(400, browser, [&]
        {
            during = posting;
            const int at = bar->findText(other);
            bar->setCurrentIndex(at);
            emit bar->activated(at);
            emit bar->textActivated(other);
        });
        QTimer::singleShot(1200, browser, [&] { holder->rollback(); });
        posting = true;
        const bool posted = data->maybeSave();
        posting = false;
        waitUntil([&] { return false; }, 1);
        waitQuiet(15);
        seen = QString("box [%1], main toolbar [%2], %3").arg(box->currentText(), bar->currentText(), state());
        together = edited && during && posted && box->currentText() == schema && bar->currentText() == schema && box->selected() == schema
                   && chosen() == a && browser->windowTitle().endsWith(a) && rowsAre(2);
        report = QString("edited %1, posted %2, picked [%3] over [%4] meanwhile %5").arg(edited).arg(posted).arg(other, schema).arg(during);
    }
    catch (const QString &said)
    {
        report = "error: " + said;
    }
    commit();
    const QString afterWait = stored(a, 1);
    step(waitStep, together && !other.isEmpty() && afterWait == "waited", QString("%1: %2; stored [%3]").arg(report, seen, afterWait));
    if (data->hasUncommitted())
        data->rollbackPosted();
    grid->revertChanges();
    // (the steps behind this one work in the schema they know)
    if (const int at = bar->findText(schema); box->currentText() != schema && at >= 0)
    {
        bar->setCurrentIndex(at);
        emit bar->activated(at);
        emit bar->textActivated(schema);
        waitQuiet(15);
    }
    wait(300);
}

// Rows posted to one table while another is on screen: what is asked and said
// of them names their table, and a changed key among them is that table's.
// The Schema Browser is given another connection while its Data tab holds
// work on the first: the tab is asked as when the browser closes, and
// nothing of the first connection is shown or written on the next.
// The Describe window (F4) belongs to the connection it was opened on: the
// tab it came from may be given another one or be closed, the window reads
// and writes where it was opened and goes when that connection closes.
void toSmokeTest::describeOwnConnectionTest()
{
    m_doing = "a Describe window whose SQL Editor is given another connection";
    const QString name = "Describe window (F4): opened from a SQL Editor that is then given another connection, it stays on the connection it "
                         "was opened on and names it and the table in its title; a cell typed there is posted and committed; it stays when "
                         "the editor's tab is closed; with a row posted and not committed it is asked before its connection closes, Cancel "
                         "keeps both, Rollback lets them go";
    const QString table = m_pg ? "tora_f4_own" : "TORA_F4_OWN";
    otherSession("drop table " + table);
    otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20))");
    otherChange("insert into " + table + " (id, name) values (1, 'one')");
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    toConfiguration &configuration = toConfigurationNewSingle::Instance();
    const QVariant own = configuration.option(ToConfiguration::Worksheet::ToplevelDescribeBool);
    configuration.setOption(ToConfiguration::Worksheet::ToplevelDescribeBool, true);
    const auto asBefore = qScopeGuard([&] { configuration.setOption(ToConfiguration::Worksheet::ToplevelDescribeBool, own); });
    const auto windows = []()
    {
        QList<toDescribe*> all;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toDescribe *window = qobject_cast<toDescribe*>(top))
                if (window->isVisible())
                    all << window;
        return all;
    };
    for (toDescribe *left : windows())
        left->close();
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    const QString schema = sheet ? sheet->schema() : QString();
    QString why;
    toConnection *second = sheet ? otherConnection(schema, why) : nullptr;
    QPointer<toWorksheet> tab(sheet);
    const auto closed = qScopeGuard([&]
    {
        for (toDescribe *left : windows())
        {
            // (a cell that could not be posted would keep the window and its connection open)
            for (toResultTableData *each : left->findChildren<toResultTableData*>())
            {
                each->cancelEdit();
                if (each->hasUncommitted())
                    each->rollbackPosted();
            }
            wait(300);
            left->close();
        }
        if (tab)
        {
            tab->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(tab);
            wait(300);
        }
        dropOtherConnection(second);
    });
    if (!sheet || !second || &sheet->connection() != m_connection)
    {
        step(name, false, !sheet ? QString("no SQL Editor") : !second ? "no second connection: " + why : QString("the SQL Editor is not on the first connection"));
        return;
    }
    // (no Schema Browser was open on the second connection: its list of objects need not know the table. Oracle: the row
    // address is the key only of what that list knows as a table, so there it is told, as a Schema Browser's list tells it)
    waitUntil([&] { return !second->getCache().cacheRefreshRunning(); }, 60);
    if (m_oracle && !second->getCache().findEntry(toCache::ObjectRef(schema, table, schema)))
        second->getCache().upsertEntry(new toCache::CacheEntry(schema, table, "TABLE", ""));
    const bool known = second->getCache().findEntry(toCache::ObjectRef(schema, table, schema)) != nullptr;
    // the editor goes to the second connection, and the window is opened there
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    sheet->setConnection(*second);
    wait(1000);
    waitQuiet(15);
    const bool there = &sheet->connection() == second;
    const QString written = schema.isEmpty() ? table : schema + "." + table;
    sheet->editor()->setText("select * from " + written);
    sheet->editor()->setCursorPosition(0, 14 + written.size() - 2);
    sheet->editor()->setFocus();
    QCoreApplication::processEvents();
    const bool described = trigger(sheet, "Describe under cursor");
    QPointer<toDescribe> window;
    waitUntil([&]
    {
        const QList<toDescribe*> all = windows();
        window = all.isEmpty() ? nullptr : all.first();
        return !window.isNull();
    }, 15);
    waitQuiet(15);
    if (window)
        for (QTabWidget *tabs : window->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Data" && tabs->currentIndex() != i)
                    tabs->setCurrentIndex(i);
    toResultTableData *data = window ? window->findChild<toResultTableData*>() : nullptr;
    toResultTableViewEdit *grid = data ? data->findChild<toResultTableViewEdit*>() : nullptr;
    const bool read = grid && waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 1; }, 20);
    waitQuiet(15);
    if (!described || !window || !read)
    {
        step(name, false, QString("the second connection knows the table: %5; the editor is on it: %1; Describe was run: %2; a window opened: %3; "
                                  "its Data page shows the row: %4").arg(there).arg(described).arg(!window.isNull()).arg(read).arg(known));
        return;
    }
    // the editor goes back to the first connection: the window stays where it was opened
    sheet->editor()->setModified(false);
    sheet->setConnection(*m_connection);
    wait(1000);
    waitQuiet(15);
    const bool back = &sheet->connection() == m_connection;
    const bool stays = !window.isNull() && &toConnection::currentConnection(window) == second;
    const QString title = window ? window->windowTitle() : QString();
    const bool named = title.contains(table, Qt::CaseInsensitive) && title.contains(second->description());
    bool typed = false, posted = false;
    QString stored, saidAtPost;
    if (window && stays)
    {
        const RecordForm form(data, grid);
        typed = grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), "typed", Qt::EditRole);
        data->save();
        posted = waitUntil([&] { return data->hasUncommitted(); }, 15);
        waitQuiet(15);
        saidAtPost = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    saidAtPost += " | " + message->Message->text();
                    message->Message->clear();
                    message->hide();
                }
        data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        stored = otherSession("select name from " + table + " where id = 1");
    }
    // the editor's tab is closed: the window is not its child
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(500);
    waitQuiet(15);
    const bool outlives = tab.isNull() && !window.isNull() && window->isVisible();
    // its connection is to close while a row waits: asked, and Cancel keeps the connection and the window
    bool waits = false, kept = false;
    QString asked;
    if (outlives)
    {
        const QScopedValueRollback<bool> answers(m_answersOwn, true);
        const auto answerWith = [this, &asked](const QString &button)
        {
            const auto tries = std::make_shared<int>(0);
            const auto press = std::make_shared<std::function<void()>>();
            *press = [this, button, tries, press, &asked]()
            {
                if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                    for (QAbstractButton *each : box->buttons())
                        if (each->text().remove('&') == button)
                        {
                            asked = box->text().simplified();
                            each->click();
                            return;
                        }
                if (++*tries < 12)
                    QTimer::singleShot(250, this, *press);
            };
            QTimer::singleShot(250, this, *press);
        };
        const RecordForm form(data, grid);
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 1; }, 15);
        if (grid->editModel() && grid->editModel()->rowCount() == 1
                && grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), "left", Qt::EditRole))
        {
            data->save();
            waits = waitUntil([&] { return data->hasUncommitted(); }, 15);
            waitQuiet(15);
        }
        const QPointer<toConnection> alive(second);
        answerWith("Cancel");
        toConnectionRegistrySing::Instance().changeConnection(*m_connection);
        toConnectionRegistrySing::Instance().removeConnection(second);
        wait(3500);
        kept = waits && !asked.isEmpty() && alive && !window.isNull() && window->isVisible() && data->hasUncommitted();
        answerWith("Rollback");
        dropOtherConnection(second);
        second = nullptr;
        wait(3500);
    }
    else
    {
        dropOtherConnection(second);
        second = nullptr;
        wait(500);
    }
    const bool went = window.isNull() && windows().isEmpty();
    const QString atEnd = otherSession("select name from " + table + " where id = 1");
    step(name, there && back && stays && named && typed && posted && stored == "typed" && outlives && kept && went && atEnd == "typed",
         QString("the editor went to the second connection %1 and back %2; the window stayed on the second: %3; title [%4]; typed %5, posted "
                 "%6 (said [%10]), the table holds [%7]; still there after its tab closed: %8; a second change waits: %11, asked [%12], after Cancel "
                 "connection and window are there with it: %13; after Rollback the window is gone: %9 and the table holds [%14]; the "
                 "second connection's list of objects knew the table: %15")
             .arg(there).arg(back).arg(stays).arg(title.left(80)).arg(typed).arg(posted).arg(stored).arg(outlives).arg(went)
             .arg(saidAtPost.simplified().left(80)).arg(waits).arg(asked.left(60)).arg(kept).arg(atEnd).arg(known));
}

void toSmokeTest::leaveConnectionDataTest()
{
    m_doing = "a Schema Browser given another connection";
    const QString refusedStep = "Schema Browser: given another connection with a cell typed that the database refuses, the browser stays on its "
                                "connection with the cell",
                  rolledStep = "Data tab: Rollback in the question about rows posted and not committed puts the grid back to what the table "
                               "holds, as the tab's own Rollback does",
                  typedStep = "Schema Browser: given another connection with a cell typed and not posted, the cell is posted where it was typed "
                              "and the question comes; Cancel leaves the browser on its connection with the row waiting; Rollback takes it to "
                              "the other one with no row and nothing waiting, and the table read there shows what is stored",
                  postedStep = "Schema Browser: given another connection with a row posted and not committed, Commit stores it where it was "
                               "posted; a change made after that waits on the connection the browser is on";
    const QString table = m_pg ? "tora_leave_data" : "TORA_LEAVE_DATA";
    otherSession("drop table " + table);
    otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20))");
    otherChange("insert into " + table + " (id, name) values (1, 'one')");
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    toBrowser *browser = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("Schema Browser") && tool->canHandle(*m_connection))
            browser = qobject_cast<toBrowser*>(tool->createWindow());
    waitQuiet(15);
    QString why;
    toConnection *second = browser ? otherConnection(browser->schema(), why) : nullptr;
    const auto closed = qScopeGuard([&]
    {
        if (browser)
        {
            for (toResultTableData *each : browser->findChildren<toResultTableData*>())
                if (each->hasUncommitted())
                    each->rollbackPosted();
            wait(300);
            toWorkSpaceSingle::Instance().closeToolWidget(browser);
            wait(300);
        }
        dropOtherConnection(second);
    });
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!browser || !second || &browser->connection() != m_connection || !openData(browser, table, data, grid))
    {
        step(typedStep, false, !browser ? QString("no Schema Browser") : !second ? "no second connection: " + why : QString("the Data page did not open"));
        return;
    }
    // the question, answered by its button; what it asked is kept
    QString asked;
    const auto answerWith = [this, &asked](const QString &button)
    {
        asked.clear();
        const auto tries = std::make_shared<int>(0);
        const auto press = std::make_shared<std::function<void()>>();
        *press = [this, button, tries, press, &asked]()
        {
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                for (QAbstractButton *each : box->buttons())
                    if (each->text().remove('&') == button)
                    {
                        asked = box->text().simplified();
                        each->click();
                        return;
                    }
            if (++*tries < 12)
                QTimer::singleShot(250, this, *press);
        };
        QTimer::singleShot(250, this, *press);
    };
    const auto type = [&](const QString &value)
    {
        const RecordForm form(data, grid);
        return grid->editModel() && grid->editModel()->rowCount() == 1
               && grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), value, Qt::EditRole);
    };
    const auto shown = [&]()
    {
        const RecordForm form(data, grid);
        return grid->editModel() && grid->editModel()->rowCount() == 1 ? grid->editModel()->index(0, form.column("name")).data(Qt::EditRole).toString()
                                                                       : QString("no row");
    };
    const auto stored = [&]() { return otherSession("select name from " + table + " where id = 1"); };
    const QScopedValueRollback<bool> own(m_answersOwn, true);

    const QString title = browser->windowTitle();

    // ---- a cell the database refuses
    const bool tooLong = type(QString(30, QChar('x')));
    browser->setConnection(*second);
    wait(1500);
    waitQuiet(15);
    const bool kept = &browser->connection() == m_connection && browser->windowTitle() == title && data->hasPending() && !data->hasUncommitted();
    const QString inCell = shown();
    for (QWidget *top : QApplication::topLevelWidgets())
        if (toMessage *message = qobject_cast<toMessage*>(top))
            if (message->isVisible())
            {
                message->Message->clear();
                message->hide();
            }
    data->cancelEdit();
    wait(300);
    waitQuiet(15);
    step(refusedStep, tooLong && kept && inCell.size() == 30 && !data->hasPending() && stored() == "one",
         QString("typed %1; still on its connection with the cell and nothing posted: %2, the cell holds %3 characters; after the edit was "
                 "given up something waits: %4; the table holds [%5]")
             .arg(tooLong).arg(kept).arg(inCell.size()).arg(data->hasPending()).arg(stored()));

    // ---- Rollback in the question, and the tab stays
    const bool changed = type("rolled");
    data->save();
    const bool unsaved = waitUntil([&] { return data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString before = shown();
    answerWith("Rollback");
    const bool may = data->mayClose();
    waitUntil([&] { return shown() == "one"; }, 10);
    waitQuiet(15);
    const QString askedThen = asked;
    step(rolledStep, changed && unsaved && before == "rolled" && may && !askedThen.isEmpty() && !data->hasUncommitted() && !data->hasPending()
                     && shown() == "one" && stored() == "one",
         QString("typed %1 and posted %2, the grid showed [%3]; asked: [%4]; may close: %5; after Rollback something waits: %6, the grid "
                 "shows [%7] and the table holds [%8]")
             .arg(changed).arg(unsaved).arg(before, askedThen.left(80)).arg(may).arg(data->hasUncommitted() || data->hasPending())
             .arg(shown(), stored()));

    // ---- a cell typed and not posted
    const bool typed = type("typed");
    answerWith("Cancel");
    browser->setConnection(*second);
    wait(3500);
    const QString atCancel = asked;
    const bool stayed = &browser->connection() == m_connection && browser->windowTitle() == title && data->hasUncommitted();
    answerWith("Rollback");
    browser->setConnection(*second);
    wait(3500);
    waitQuiet(15);
    const bool moved = &browser->connection() == second && !data->hasPending() && (!grid->editModel() || grid->editModel()->rowCount() == 0);
    const QString afterRollback = stored();
    const bool again = openData(browser, table, data, grid);
    wait(500);
    waitQuiet(15);
    const bool quiet = again && !data->hasPending();
    const QString there = again ? shown() : QString("not opened");
    step(typedStep, typed && !atCancel.isEmpty() && stayed && moved && afterRollback == "one" && quiet && there == "one",
         QString("typed %1; asked: [%2]; after Cancel on its connection with the row waiting: %3; after Rollback on the other one with no row: "
                 "%4; the table holds [%5]; read there with nothing waiting: %6, showing [%7]")
             .arg(typed).arg(atCancel.left(120)).arg(stayed).arg(moved).arg(afterRollback).arg(quiet).arg(there));
    if (!again)
        return;

    // ---- a row posted and not committed, on the connection the browser is on now
    const bool retyped = type("kept");
    data->save();
    const bool posted = waitUntil([&] { return data->hasUncommitted(); }, 15);
    waitQuiet(15);
    answerWith("Commit");
    browser->setConnection(*m_connection);
    wait(3500);
    waitQuiet(15);
    const QString atCommit = asked;
    const bool back = &browser->connection() == m_connection && !data->hasPending();
    const QString afterCommit = stored();
    const bool third = openData(browser, table, data, grid);
    const bool next = third && type("next");
    if (next)
        data->save();
    const bool waits = next && waitUntil([&] { return data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString unseen = stored();
    if (waits)
        data->rollbackPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    step(postedStep, retyped && posted && !atCommit.isEmpty() && back && afterCommit == "kept" && waits && unseen == "kept" && stored() == "kept",
         QString("posted on the other connection %1; asked: [%2]; back on the first with nothing waiting: %3; the table holds [%4]; the next "
                 "change waits: %5, the table still holds [%6], after its rollback [%7]")
             .arg(retyped && posted).arg(atCommit.left(120)).arg(back).arg(afterCommit).arg(waits).arg(unseen, stored()));
}

void toSmokeTest::postedElsewhereTest(toBrowser *browser)
{
    m_doing = "rows posted to a table that is no longer on screen";
    const QString a = m_pg ? "tora_post_a" : "TORA_POST_A", b = m_pg ? "tora_post_b" : "TORA_POST_B";
    const QString saidStep = "Data tab: rows posted to one table, then another table picked: the question, Commit and Rollback name the table that holds the rows",
                  keyStep = "Data tab, single record view: a key changed in one table and rolled back leaves the view on its own row of the table on screen";
    for (const QString &table : { a, b })
    {
        otherSession("drop table " + table);
        otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20))");
        otherChange("insert into " + table + " (id, name) values (5, 'five')");
    }
    otherChange("insert into " + b + " (id, name) values (9, 'nine')");
    const auto gone = qScopeGuard([&]
    {
        otherSession("drop table " + a);
        otherSession("drop table " + b);
    });
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, a, data, grid))
    {
        step(saidStep, false, "the Data page of the first table did not open");
        return;
    }
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->setText(a.left(a.size() - 1));
    wait(400);
    waitQuiet(15);
    RecordForm form(data, grid);
    QAction *post = form.act("Post"), *commit = form.act("Commit the rows posted here"), *rollback = form.act("Roll back the rows posted here");
    if (!post || !commit || !rollback)
    {
        step(saidStep, false, "no Post, Commit or Rollback");
        return;
    }
    const auto pick = [&](const QString &table, int rows)
    {
        return browserPick(browser, table)
               && waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == rows; }, 15);
    };
    // the row of id 5 in the first table is changed and posted, then the other table is picked
    const auto postAndLeave = [&](const QString &column, const QString &value)
    {
        const bool there = pick(a, 1);
        const bool typed = there && grid->editModel()->setData(grid->editModel()->index(0, form.column(column)), value, Qt::EditRole);
        post->trigger();
        const bool posted = waitUntil([&] { return data->hasUncommitted(); }, 15);
        waitQuiet(15);
        return typed && posted && pick(b, 2);
    };
    // what the status line says while a button does its work
    const auto press = [&](QAction *button)
    {
        QStringList heard;
        const QMetaObject::Connection hears = connect(m_window->statusBar(), &QStatusBar::messageChanged, this, [&heard](const QString &text)
        {
            if (text.contains("the rows posted to"))
                heard << text.simplified();
        });
        button->trigger();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        wait(500);
        waitQuiet(15);
        disconnect(hears);
        return heard.join(" / ");
    };
    const auto names = [&](const QString &text) { return text.contains(a) && !text.contains(b); };

    const bool one = postAndLeave("name", "kept");
    QString asked;
    {
        const QScopedValueRollback<bool> own(m_answersOwn, true);
        QTimer watch;
        connect(&watch, &QTimer::timeout, this, [&]
        {
            QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
            if (!box || !asked.isEmpty())
                return;
            asked = box->text().simplified();
            for (QAbstractButton *button : box->buttons())
                if (button->text().remove('&') == "Cancel")
                    button->click();
        });
        watch.start(100);
        if (one)
            data->mayClose();
    }
    const QString committed = press(commit);
    const QString inA = otherSession("select name from " + a + " where id = 5");
    const bool two = postAndLeave("name", "dropped");
    const QString back = press(rollback);
    const QString thenA = otherSession("select name from " + a + " where id = 5");
    step(saidStep, one && two && names(asked) && names(committed) && names(back) && inA == "kept" && thenA == "kept",
         QString("posted and left %1 %2; asked: %3; Commit said: %4; Rollback said: %5; the first table holds [%6], then [%7]")
         .arg(one).arg(two).arg(asked.left(120), committed.left(90), back.left(90), inA, thenA));

    const bool three = postAndLeave("id", "9");
    const toResultRecord *shown = data->findChild<toResultRecord*>();
    const auto shows = [&]()
    {
        return !shown || shown->row() < 0 ? QString("no row") : grid->editModel()->index(shown->row(), form.column("name")).data(Qt::EditRole).toString();
    };
    const bool viewed = three && form.show("name", "nine");
    wait(300);
    const QString before = shows();
    press(rollback);
    const QString after = shows();
    // what is typed now belongs to the row the view shows
    if (shown && shown->row() >= 0)
    {
        form.typeLine("name", "typed");
        wait(300);
        post->trigger();
        waitUntil([&] { return data->hasUncommitted(); }, 15);
        press(commit);
    }
    form.single->setChecked(false);
    wait(300);
    const QString five = otherSession("select name from " + b + " where id = 5"), nine = otherSession("select name from " + b + " where id = 9");
    step(keyStep, three && viewed && before == "nine" && after == "nine" && five == "five" && nine == "typed",
         QString("posted and left %1, the view showed [%2], after the rollback [%3]; id 5 holds [%4], id 9 [%5]").arg(three).arg(before, after, five, nine));
    if (data->hasUncommitted())
        data->rollbackPosted();
    grid->revertChanges();
    grid->slotStop();
    wait(500);
}

// Add pressed and nothing typed: the empty row stays where it is, whatever
// way it is left, and is never sent. Refresh, Delete and another table take
// it out.
void toSmokeTest::untouchedRowTest(toBrowser *browser)
{
    const QString a = m_pg ? "tora_untouched_a" : "TORA_UNTOUCHED_A", b = m_pg ? "tora_untouched_b" : "TORA_UNTOUCHED_B";
    m_doing = "a new row nobody typed into";
    const QString name = "Data tab: a new row nobody typed into stays where it is when it is left, with Commit, Post, Read Only, Add once more and on closing: "
                         "nothing is posted and nothing is asked; Refresh, Delete and another table take it out, and what was typed into another row is "
                         "stored alone";
    for (const QString &table : { a, b })
    {
        otherSession("drop table " + table);
        otherSession("create table " + table + (m_oracle ? " (ID number generated by default as identity primary key, NOTE varchar2(20) default 'new')"
                                                : m_pg ? " (id int generated by default as identity primary key, note varchar(20) default 'new')"
                                                       : " (ID int auto_increment primary key, NOTE varchar(20) default 'new')"));
        otherChange("insert into " + table + " (note) values ('one')");
        otherChange("insert into " + table + " (note) values ('two')");
    }
    const auto gone = qScopeGuard([&]
    {
        otherSession("drop table " + a);
        otherSession("drop table " + b);
    });
    const auto stored = [&]()
    {
        return otherSession(m_oracle ? "select listagg(NOTE, ' ') within group (order by ID) from " + a
                            : m_pg ? "select string_agg(note, ' ' order by id) from " + a
                                   : "select group_concat(NOTE order by ID separator ' ') from " + a);
    };
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, a, data, grid))
    {
        step(name, false, "the Data tab did not open");
        return;
    }
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->setText(a.left(a.size() - 1));
    wait(400);
    waitQuiet(15);
    RecordForm form(data, grid);
    QAction *add = form.act("Add a new record"), *commit = form.act("Commit the rows posted here");
    QCheckBox *readOnly = nullptr;
    for (QCheckBox *each : data->findChildren<QCheckBox*>())
        if (each->text().remove('&') == "Read Only")
            readOnly = each;
    if (!add || !commit || !readOnly)
    {
        step(name, false, QString("no Add %1, no Commit %2 or no Read Only %3").arg(!add).arg(!commit).arg(!readOnly));
        return;
    }
    QStringList wrong, did;
    const auto rows = [&]() { return grid->editModel() ? grid->editModel()->rowCount() : -1; };
    const auto ready = [&]()
    {
        return waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && rows() >= 2; }, 15);
    };
    // Add with the button; then the way out, and what is left of the row
    const auto way = [&](const QString &how, const std::function<void()> &leave, int expected = 3)
    {
        // (the rows as the table has them: an empty row of the way before goes with the reading)
        data->refreshWarn();
        waitQuiet(15);
        waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && rows() == 2; }, 15);
        grid->setFocus();
        grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
        add->trigger();
        wait(200);
        const bool added = rows() == 3 && grid->editModel()->rowAdded(grid->currentIndex().row());
        leave();
        wait(300);
        waitQuiet(15);
        const int left = rows();
        const bool waits = data->hasUncommitted();
        const bool toPost = grid->editModel() && grid->editModel()->changed();
        if (waits)
            data->rollbackPosted();
        wait(200);
        waitQuiet(15);
        const QString holds = stored();
        const QString seen = QString("%1: added %2, %3 rows after, something to post %4, posted %5, the table holds [%6]").arg(how).arg(added).arg(left).arg(toPost).arg(waits).arg(holds);
        (added && left == expected && !toPost && !waits && holds == "one two" ? did : wrong) << seen;
    };
    way("another row", [&] { grid->setCurrentIndex(grid->editModel()->index(0, form.column("note"))); });
    way("the last row", [&] { grid->setCurrentIndex(grid->editModel()->index(rows() - 1, form.column("note"))); });
    way("Commit", [&] { commit->trigger(); });
    way("Post", [&] { data->save(); });
    way("Read Only", [&] { readOnly->setChecked(true); wait(200); });
    readOnly->setChecked(false);
    wait(200);
    way("closing", [&]
    {
        // (a question here would be answered with Cancel by nobody: it is counted)
        if (!data->mayClose())
            wrong << "closing: the tab does not close";
    });
    way("Add once more", [&] { add->trigger(); }, 4);
    way("Refresh", [&] { data->refreshWarn(); waitQuiet(15); waitUntil([&] { return rows() == 2; }, 10); }, 2);
    way("Delete", [&]
    {
        grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        if (QAction *del = form.act("Delete current record from table"))
            del->trigger();
    }, 2);
    way("another table", [&] { browserPick(browser, b); }, 2);
    browserPick(browser, a);
    ready();
    // a value typed into the row beside it, then Add and Commit: the value alone is stored
    const int two = form.rowOf("note", "two");
    const bool typed = two >= 0 && grid->editModel()->setData(grid->editModel()->index(two, form.column("note")), "typed", Qt::EditRole);
    add->trigger();
    wait(500);
    waitQuiet(15);
    commit->trigger();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString after = stored();
    if (!typed || after != "one typed")
        wrong << QString("a value typed, Add, Commit: typed %1, the table holds [%2]").arg(typed).arg(after);
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    if (data->hasUncommitted())
        data->rollbackPosted();
    grid->revertChanges();
    wait(300);
}

// The empty row stays when a click leaves it, so nothing moves under the
// pointer: the row that is clicked is the one that is marked then and the one
// that Delete deletes, and a double click opens the cell it was aimed at
void toSmokeTest::untouchedClickTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_untouched_click" : "TORA_UNTOUCHED_CLICK";
    m_doing = "a click that leaves a new row nobody typed into";
    const QString name = "Data tab: a click that leaves a new row nobody typed into marks the row that was clicked, and Delete deletes that one; a double "
                         "click that leaves a new row, typed into or not, opens the cell it was aimed at, and what is typed is stored in that row";
    otherSession("drop table " + table);
    otherSession("create table " + table + (m_oracle ? " (ID number primary key, NOTE varchar2(20))" : " (ID int primary key, NOTE varchar(20))"));
    const auto gone = qScopeGuard([&] { otherSession("drop table " + table); });
    for (int i = 1; i <= 8; ++i)
        otherChange(QString("insert into %1 values (%2, 'row %2')").arg(table).arg(i));
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        step(name, false, "the Data tab did not open");
        return;
    }
    RecordForm form(data, grid);
    QAction *add = form.act("Add a new record"), *remove = form.act("Delete current record from table");
    if (!add || !remove)
    {
        step(name, false, "no Add or no Delete");
        return;
    }
    const auto click = [](QWidget *on, const QPoint &at)
    {
        QMouseEvent down(QEvent::MouseButtonPress, at, on->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(on, &down);
        QMouseEvent up(QEvent::MouseButtonRelease, at, on->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(on, &up);
    };
    const auto cell = [&](const QString &id)
    {
        const QModelIndex at = grid->editModel()->index(form.rowOf("id", id), form.column("note"));
        grid->scrollTo(at);
        click(grid->viewport(), grid->visualRect(at).center());
    };
    const auto number = [&](const QString &id)
    {
        QHeaderView *header = grid->verticalHeader();
        const int row = form.rowOf("id", id);
        click(header->viewport(), QPoint(header->width() / 2, header->sectionViewportPosition(row) + header->sectionSize(row) / 2));
    };
    // as a hand clicks, delivered as the window system does: the button is
    // down for a moment, and the mouse moves a little meanwhile
    const auto held = [&](const QString &id)
    {
        static int stamp = 500000;
        const QModelIndex cellAt = grid->editModel()->index(form.rowOf("id", id), form.column("note"));
        grid->scrollTo(cellAt);
        QWidget *on = grid->viewport(), *top = on->window();
        QWindow *native = top->windowHandle();
        if (!native)
            return;
        const QPoint at = grid->visualRect(cellAt).center(), beside = at + QPoint(2, 1);
        stamp += 1000;
        qt_handleMouseEvent(native, on->mapTo(top, at), on->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::NoModifier, stamp);
        wait(80);
        qt_handleMouseEvent(native, on->mapTo(top, beside), on->mapToGlobal(beside), Qt::LeftButton, Qt::NoButton, QEvent::MouseMove, Qt::NoModifier, stamp + 80);
        wait(80);
        qt_handleMouseEvent(native, on->mapTo(top, beside), on->mapToGlobal(beside), Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier, stamp + 160);
        QApplication::processEvents();
    };
    QStringList wrong, did;
    const auto way = [&](const QString &how, const QString &from, const QString &to, const std::function<void(const QString &)> &leave, bool atOnce)
    {
        waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == 8; }, 15);
        cell(from);
        wait(200);
        add->trigger();
        wait(200);
        const bool added = grid->editModel()->rowCount() == 9 && grid->editModel()->rowAdded(grid->currentIndex().row());
        leave(to);
        if (!atOnce)
            wait(300);
        QStringList marked;
        for (const QModelIndex &each : grid->selectionModel()->selectedRows(form.column("id")))
            marked << each.data(Qt::EditRole).toString();
        if (marked.isEmpty())
            for (const QModelIndex &each : grid->selectionModel()->selectedIndexes())
                marked << each.sibling(each.row(), form.column("id")).data(Qt::EditRole).toString();
        marked.removeDuplicates();
        remove->trigger();
        waitUntil([&] { return data->hasUncommitted(); }, 10);
        waitQuiet(15);
        const int left = grid->editModel()->rowCount();
        data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        const QString holds = otherSession(m_oracle ? "select listagg(ID, ' ') within group (order by ID) from " + table
                                           : m_pg ? "select string_agg(id::text, ' ' order by id) from " + table
                                                  : "select group_concat(ID order by ID separator ' ') from " + table);
        const QString expected = QString("1 2 3 4 5 6 7 8").remove(" " + to);
        const QString seen = QString("%1: added %2, marked [%3], %4 rows left in the grid, the table holds [%5]").arg(how).arg(added).arg(marked.join(',')).arg(left).arg(holds);
        // (seven rows of the table and the empty one, which stays)
        (added && marked == QStringList { to } && left == 8 && holds == expected ? did : wrong) << seen;
        otherChange("delete from " + table);
        for (int i = 1; i <= 8; ++i)
            otherChange(QString("insert into %1 values (%2, 'row %2')").arg(table).arg(i));
        data->refresh();
        waitQuiet(15);
    };
    way("a cell below", "2", "5", cell, false);
    way("a row's number below", "2", "5", number, false);
    way("a cell above", "5", "3", cell, false);
    way("a cell below, Delete before anything else is handled", "2", "5", cell, true);
    way("a cell below, the button held a moment and the mouse moved a little", "2", "5", held, false);
    // a double click: both presses are for one row, and the keys after them too
    const auto twice = [&](const QString &how, bool typedInto)
    {
        waitUntil([&] { return grid->editModel() && grid->editModel()->state() == toResultModelEdit::Ready && grid->editModel()->rowCount() == 8; }, 15);
        cell("2");
        wait(200);
        add->trigger();
        wait(200);
        const int fresh = grid->currentIndex().row();
        bool added = grid->editModel()->rowCount() == 9 && grid->editModel()->rowAdded(fresh);
        if (added && typedInto)
            added = grid->editModel()->setData(grid->editModel()->index(fresh, form.column("id")), "9", Qt::EditRole)
                    && grid->editModel()->setData(grid->editModel()->index(fresh, form.column("note")), "nn", Qt::EditRole);
        const QModelIndex aimed = grid->editModel()->index(form.rowOf("id", "5"), form.column("note"));
        grid->scrollTo(aimed);
        form.doubleClick(grid->viewport(), grid->visualRect(aimed).center());
        wait(300);
        waitQuiet(15);
        for (const QChar c : QString("dbl"))
            form.key(Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
        form.key(Qt::Key_Return, "\r");
        wait(200);
        data->save();
        wait(300);
        waitQuiet(15);
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString holds = otherSession(m_oracle ? "select listagg(ID || ':' || NOTE, ' ') within group (order by ID) from " + table + " where NOTE not like 'row %'"
                                           : m_pg ? "select string_agg(id::text || ':' || note, ' ' order by id) from " + table + " where note not like 'row %'"
                                                  : "select group_concat(concat(ID, ':', NOTE) order by ID separator ' ') from " + table + " where NOTE not like 'row %'");
        const QString expected = typedInto ? "5:dbl 9:nn" : "5:dbl";
        (added && holds == expected ? did : wrong) << QString("%1: added %2, the rows changed in the table are [%3] (wanted [%4])").arg(how).arg(added).arg(holds, expected);
        otherChange("delete from " + table);
        for (int i = 1; i <= 8; ++i)
            otherChange(QString("insert into %1 values (%2, 'row %2')").arg(table).arg(i));
        data->refresh();
        waitQuiet(15);
    };
    twice("a double click below an empty new row", false);
    twice("a double click below a new row that was typed into", true);
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    if (data->hasUncommitted())
        data->rollbackPosted();
    grid->revertChanges();
    wait(300);
}

// Dragging the mouse over cells marks them and writes nothing; nothing can be
// dropped into the grid. Under Read Only the model itself changes no row,
// and what was typed before the tick is posted at the tick.
void toSmokeTest::dragOverCellsTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_drag_cells" : "TORA_DRAG_CELLS";
    m_doing = "dragging over cells " + table;
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + " primary key, name varchar(20), note varchar(20))");
    for (int id = 1; id <= 4; ++id)
        otherChange(QString("insert into %1 (id, name, note) values (%2, 'name %2', %3)").arg(table).arg(id).arg(id == 2 ? QString("null") : QString("'note %1'").arg(id)));
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    const QString name = "Data tab: the mouse dragged over cells marks them and changes none, a NULL stays NULL and no row is added; under Read Only "
                         "the model changes no row by any way, and what was typed before the tick is posted at the tick or the box stays unticked";
    if (made.startsWith("error") || !openData(browser, table, data, grid))
    {
        step(name, false, "the table was not made or its Data tab did not open: " + made.left(120));
        otherSession("drop table " + table);
        return;
    }
    RecordForm form(data, grid);
    QCheckBox *readOnly = nullptr;
    for (QCheckBox *box : data->findChildren<QCheckBox*>())
        if (box->text().remove('&') == "Read Only")
            readOnly = box;
    QStringList wrong, stood;
    if (!readOnly)
        wrong << "the Read Only box was not found";
    else
    {
        // the box clicked with the mouse; in a bar too narrow for it, where it is in the bar's menu, by itself
        const auto tick = [&]()
        {
            if (readOnly->isVisible())
                form.click(readOnly);
            else
                readOnly->click();
        };
        if (readOnly->isChecked())
            tick();
        // each row as id=name/note, the changes that wait, whether a post waits for its commit
        const auto state = [&]()
        {
            QStringList rows;
            for (int row = 0; grid->editModel() && row < grid->editModel()->rowCount(); ++row)
                rows << form.value(row, "id").toString() + "=" + form.value(row, "name").toString() + "/"
                        + (form.value(row, "note").isNull() ? QString("NULL") : form.value(row, "note").toString());
            std::sort(rows.begin(), rows.end());
            return QString("%1; %2 waiting; posted %3").arg(rows.join(","))
                   .arg(grid->editModel() ? grid->editModel()->changes().size() : -1).arg(data->hasUncommitted());
        };
        const QString untouched = "1=name 1/note 1,2=name 2/NULL,3=name 3/note 3,4=name 4/note 4; 0 waiting; posted 0";
        const auto whole = [&]()
        {
            if (data->hasUncommitted())
            {
                data->rollbackPosted();
                waitUntil([&] { return !data->hasUncommitted(); }, 15);
            }
            grid->revertChanges();
            waitQuiet(15);
            waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 4; }, 20);
            wait(300);
        };
        const auto cell = [&](const QString &id, const QString &heading) { return grid->editModel()->index(form.rowOf("id", id), form.column(heading)); };
        const auto middle = [&](const QString &id, const QString &heading) { return grid->visualRect(cell(id, heading)).center(); };
        // (a table without an order: the rows stand as the database gives them)
        const auto lastBottom = [&]() { return grid->visualRect(grid->editModel()->index(grid->editModel()->rowCount() - 1, form.column("name"))).bottom(); };
        // the left button pressed at one point of the grid, moved to another with the button held, and let go.
        // (Where that starts a drag, the drag runs its own loop inside the move that began it: the rest comes by timer.)
        const auto drag = [&](QPoint from, QPoint to)
        {
            static int stamp = 500000;
            form.awake();
            QWindow *native = form.window()->windowHandle();
            QWidget *port = grid->viewport();
            QWidget *window = form.window();
            if (!native)
                return;
            stamp += 5000;
            const int start = stamp;
            const auto send = [=](QPoint at, Qt::MouseButtons held, Qt::MouseButton button, QEvent::Type type, int after)
            {
                QTimer::singleShot(after, port, [=]()
                {
                    qt_handleMouseEvent(native, port->mapTo(window, at), port->mapToGlobal(at), held, button, type, Qt::NoModifier, start + after);
                });
            };
            send(from, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, 0);
            for (int i = 1; i <= 6; ++i)
                send(from + (to - from) * i / 6, Qt::LeftButton, Qt::NoButton, QEvent::MouseMove, 80 * i);
            send(to, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, 600);
            wait(1500);
            QDrag::cancel();
            wait(300);
            waitQuiet(10);
        };
        // A cell of the grid let go over a point of it, as the window system
        // delivers a drop: without a screen Qt ends every drag as it begins.
        const auto dropOn = [&](const QModelIndex &held, QPoint to)
        {
            const std::unique_ptr<QMimeData> carried(grid->model()->mimeData({ held }));
            QDragEnterEvent enter(to, Qt::CopyAction | Qt::MoveAction, carried.get(), Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(grid->viewport(), &enter);
            if (enter.isAccepted())
            {
                QDragMoveEvent move(to, Qt::CopyAction | Qt::MoveAction, carried.get(), Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(grid->viewport(), &move);
                QDropEvent drop(to, Qt::CopyAction | Qt::MoveAction, carried.get(), Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(grid->viewport(), &drop);
            }
            wait(300);
            waitQuiet(10);
        };
        const auto markedRows = [&]()
        {
            QSet<int> rows;
            for (const QModelIndex &index : grid->selectionModel()->selectedIndexes())
                rows << index.row();
            return rows.size();
        };
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 4; }, 20);
        // from the name of row 1 to the name of row 3, wherever the database put the two
        for (int row = 0; row < grid->editModel()->rowCount(); ++row)
            stood << form.value(row, "id").toString();
        const int span = qAbs(form.rowOf("id", "3") - form.rowOf("id", "1")) + 1;
        drag(middle("1", "name"), middle("3", "name"));
        if (state() != untouched || markedRows() != span)
            wrong << QString("dragged from row 1 to row 3: %1 of %2 rows marked; %3").arg(markedRows()).arg(span).arg(state());
        whole();
        // a cell that is NULL, pressed while the hand moves a little
        drag(middle("2", "note"), middle("2", "note") + QPoint(12, 0));
        if (state() != untouched)
            wrong << "a NULL cell pressed with the hand moving: " + state();
        whole();
        // let go below the last row
        drag(middle("1", "name"), QPoint(middle("4", "name").x(), lastBottom() + 30));
        if (state() != untouched)
            wrong << "let go below the last row: " + state();
        whole();
        // what such a drag ended in: the cell dropped on another one, a NULL on a text, and on the space below the rows
        const QPoint below(middle("4", "name").x(), lastBottom() + 30);
        const auto drops = [&](const QString &when)
        {
            dropOn(cell("1", "name"), middle("3", "name"));
            if (state() != untouched)
                wrong << when + "a name dropped on another: " + state();
            whole();
            dropOn(cell("2", "note"), middle("3", "note"));
            if (state() != untouched)
                wrong << when + "a NULL dropped on a text: " + state();
            whole();
            dropOn(cell("1", "name"), below);
            if (state() != untouched)
                wrong << when + "a name dropped below the last row: " + state();
            whole();
        };
        drops(QString());
        // Read Only: the same, and the model asked directly
        tick();
        wait(300);
        drops("under Read Only, ");
        drag(middle("1", "name"), middle("3", "name"));
        toResultModelEdit *model = grid->editModel();
        const bool set = model->setData(cell("1", "name"), "other", Qt::EditRole);
        const int added = model->addRow();
        const bool deleted = model->deleteRow(cell("4", "name"));
        if (!readOnly->isChecked() || state() != untouched || set || added >= 0 || deleted)
            wrong << QString("under Read Only (ticked %1): a value set %2, a row added %3, a row deleted %4; %5")
                     .arg(readOnly->isChecked()).arg(set).arg(added >= 0).arg(deleted).arg(state());
        if (readOnly->isChecked())
            tick();
        whole();
        // a cell in edit when Read Only is ticked: posted at the tick, and nothing after it
        const auto type = [&](const QString &id, const QString &heading, const QString &text)
        {
            form.click(grid->viewport(), middle(id, heading));
            grid->QAbstractItemView::edit(cell(id, heading));
            QApplication::processEvents();
            for (int i = 0; i < 12; ++i)
                form.key(Qt::Key_Backspace);
            for (const QChar c : text)
                form.key(c.isDigit() ? Qt::Key_0 + c.digitValue() : Qt::Key_A + (c.toUpper().unicode() - 'A'), QString(c));
        };
        type("1", "name", "zz");
        tick();
        waitUntil([&] { return data->hasUncommitted(); }, 10);
        waitQuiet(15);
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 4; }, 20);
        const QString atTick = state();
        form.click(grid->viewport(), middle("3", "name"));
        wait(500);
        waitQuiet(15);
        const QString typed = "1=zz/note 1,2=name 2/NULL,3=name 3/note 3,4=name 4/note 4; 0 waiting; posted 1";
        if (!readOnly->isChecked() || atTick != typed || state() != typed)
            wrong << QString("a cell in edit, then Read Only ticked (%1): at the tick [%2], after a click on another row [%3]")
                     .arg(readOnly->isChecked()).arg(atTick, state());
        whole();
        if (readOnly->isChecked())
            tick();
        wait(300);
        // the same with a value the database refuses (the key of another row): the box stays unticked
        type("1", "id", "2");
        tick();
        wait(1500);
        waitQuiet(15);
        const bool ticked = readOnly->isChecked();
        const QString stored = otherSession("select count(*) from " + table + " where id = 1 and name = 'name 1'");
        if (ticked || stored != "1" || data->hasUncommitted())
            wrong << QString("a cell in edit whose post fails, then Read Only ticked: the box is ticked %1, row 1 is in the table %2, posted %3")
                     .arg(ticked).arg(stored).arg(data->hasUncommitted());
        if (readOnly->isChecked())
            tick();
        whole();
    }
    const bool right = wrong.isEmpty();
    wrong << "the rows stood " + stood.join(",");
    step(name, right, wrong.join(" || "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (grid)
        grid->revertChanges();
    wait(300);
    otherSession("drop table " + table);
}

void toSmokeTest::newRowDefaultsTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_new_defaults" : "TORA_NEW_DEFAULTS";
    m_doing = "new row defaults " + table;
    otherSession("drop table " + table);
    otherSession("create table " + table
                 + (m_oracle ? " (ID number generated always as identity primary key, NOTE varchar2(20), STATE varchar2(10) default 'NEW' not null, "
                               "QTY number default 3, TWICE number generated always as (QTY * 2) virtual)"
                    : m_pg ? " (id int generated always as identity primary key, note varchar(20), state varchar(10) default 'NEW' not null, "
                             "qty int default 3, twice int generated always as (qty * 2) stored)"
                           : " (ID int auto_increment primary key, NOTE varchar(20), STATE varchar(10) not null default 'NEW', "
                             "QTY int default 3, TWICE int generated always as (QTY * 2) stored)"));
    otherChange("insert into " + table + " (note) values ('one')");
    const QString holds = m_oracle ? "select listagg(nvl(NOTE, 'NULL') || '/' || nvl(STATE, 'NULL') || '/' || nvl(to_char(QTY), 'NULL') || '/' || "
                                     "nvl(to_char(TWICE), 'NULL'), ' ') within group (order by ID) from " + table
                          : m_pg ? "select string_agg(coalesce(note, 'NULL') || '/' || coalesce(state, 'NULL') || '/' || coalesce(qty::text, 'NULL') || '/' || "
                                   "coalesce(twice::text, 'NULL'), ' ' order by id) from " + table
                                 : "select group_concat(concat(coalesce(NOTE, 'NULL'), '/', coalesce(STATE, 'NULL'), '/', coalesce(QTY, 'NULL'), '/', "
                                   "coalesce(TWICE, 'NULL')) order by ID separator ' ') from " + table;
    const QString wanted = "one/NEW/3/6 aaa/NEW/3/6";
    QStringList heard;
    const auto said = [&](const QString &when)
    {
        const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage().simplified() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        heard << when + ": \"" + text.left(150) + "\"";
    };
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    if (!openData(browser, table, data, grid))
        wrong << "the Data tab did not open";
    else
    {
        RecordForm form(data, grid);
        QAction *add = form.act("Add a new record"), *post = form.act("Post");
        const int one = form.rowOf("note", "one");
        if (!add || !post || one < 0)
            wrong << "no Add a new record or no Post, or the row is not in the grid";
        else
        {
            grid->setFocus();
            grid->setCurrentIndex(grid->editModel()->index(one, form.column("note")));
            // a row with its note typed, and left
            add->trigger();
            wait(800);
            waitQuiet(15);
            for (const QChar c : QString("aaa"))
                form.key(Qt::Key_A, QString(c));
            form.key(Qt::Key_Return, "\r");
            wait(300);
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
            wait(800);
            waitQuiet(15);
            said("the typed row left");
            // a row nobody typed into is not sent, by the button either
            add->trigger();
            wait(800);
            waitQuiet(15);
            if (post->isEnabled())
                wrong << "with nothing but an empty new row in the grid Post is lit";
            data->save();
            wait(800);
            waitQuiet(15);
            said("Post with the empty row");
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
        }
    }
    const QString after = otherSession(holds);
    step("Data tab: a new row sends only what was typed: the key the database numbers, a default that may not be NULL, a number's default and a "
         "computed column are the database's; a row with nothing typed is not sent",
         wrong.isEmpty() && after == wanted, "[" + after + "]" + (wrong.isEmpty() ? QString() : " | " + wrong.join(" | "))
         + (wrong.isEmpty() && after == wanted ? QString() : " | " + heard.join("; ")));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// A column's name is written into a statement so that it means that column.
// One whose name begins and ends with the quote character is not taken for
// a name that is quoted already, which would be the column beside it. And a
// column of the grid that the table has no more is the database's to
// refuse, not read as something else of that name.
void toSmokeTest::exactNamesTest(toBrowser *browser)
{
    m_doing = "exact names";
    const QString table = m_pg ? "tora_exact_names" : "TORA_EXACT_NAMES";
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    const auto said = [&]()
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
    // the table in the grid, read again, with Check Changes as wanted
    const auto shown = [&](bool check)
    {
        browser->refresh();
        waitQuiet(15);
        if (!openData(browser, table, data, grid))
            return false;
        QCheckBox *mark = data->findChild<QCheckBox*>("dataChangeMark");
        if (!mark)
            return false;
        mark->setChecked(check);
        RecordForm form(data, grid);
        if (QAction *refresh = form.act("Refresh data"))
            refresh->trigger();
        wait(1200);
        waitQuiet(15);
        said();
        return grid->editModel() && grid->editModel()->rowCount() == 1;
    };
    const auto settled = [&]
    {
        if (data && grid && grid->editModel() && grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data && data->hasUncommitted())
        {
            data->rollbackPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
        }
        if (QCheckBox *mark = data ? data->findChild<QCheckBox*>("dataChangeMark") : nullptr)
            mark->setChecked(true);
        wait(500);
        waitQuiet(15);
    };
    // 1. two columns, one named note and one named with the quote characters around it
    if (!m_oracle)
    {
        const QString heading = m_pg ? "\"note\"" : "`note`";
        const QString twin = m_pg ? "\"\"\"note\"\"\"" : "```note```";
        QStringList wrong, did;
        otherSession("drop table if exists " + table);
        otherSession("create table " + table + " (id int primary key, note varchar(20), " + twin + " varchar(20))");
        for (const bool check : { true, false })
        {
            const QString what = check ? QString("Check Changes on") : QString("Check Changes off");
            otherChange("delete from " + table);
            otherChange("insert into " + table + " values (1, 'same', 'same')");
            if (!shown(check))
            {
                wrong << what + ": the Data tab did not show the row";
                continue;
            }
            RecordForm form(data, grid);
            const int plain = form.column("note"), quoted = form.column(heading);
            if (plain < 0 || quoted < 0 || plain == quoted)
            {
                wrong << what + QString(": the grid has no two columns note and %1").arg(heading);
                continue;
            }
            grid->setCurrentIndex(grid->editModel()->index(0, quoted));
            grid->editModel()->setData(grid->editModel()->index(0, quoted), "edited", Qt::EditRole);
            data->save();
            wait(1500);
            waitQuiet(15);
            const QString heard = said();
            const QString inGrid = grid->editModel()->index(0, plain).data(Qt::EditRole).toString() + "/"
                                   + grid->editModel()->index(0, quoted).data(Qt::EditRole).toString();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            const QString stored = otherSession("select concat(note, '/', " + twin + ") from " + table);
            if (stored != "same/edited" || inGrid != "same/edited")
                wrong << QString("%1: the table holds [%2], the grid showed [%3] (both wanted same/edited); said: %4").arg(what, stored, inGrid, heard.left(120));
            else
                did << what;
            settled();
        }
        step(QString("Data tab: of two columns named note and %1, the one typed into is the one written, compared and shown").arg(heading),
             wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    }
    // 2. a column named as its table, dropped by somebody since the grid read the table
    {
        QString result = "not tried";
        otherSession(m_oracle ? "drop table " + table : "drop table if exists " + table);
        otherSession("create table " + table + " (id int primary key, note varchar(20), " + table + " varchar(20))");
        otherChange("insert into " + table + " values (1, 'same', 'Rome')");
        if (shown(false))
        {
            RecordForm form(data, grid);
            otherSession("alter table " + table + " drop column " + table);
            const int note = form.column("note");
            grid->setCurrentIndex(grid->editModel()->index(0, note));
            grid->editModel()->setData(grid->editModel()->index(0, note), "edited", Qt::EditRole);
            data->save();
            wait(1500);
            waitQuiet(15);
            const QString heard = said();
            result = QString("the Post was refused %1, the change is still there %2, nothing waits for Commit %3")
                     .arg(!heard.contains("Posted", Qt::CaseSensitive) && !heard.isEmpty()).arg(grid->editModel()->changed()).arg(!data->hasUncommitted());
            settled();
            result += "; the table holds [" + otherSession("select note from " + table) + "]; said: " + heard.left(100);
        }
        step("Data tab: a column of the grid named as its table and dropped since is not read as the table's row: the Post is refused by the "
             "database, nothing is posted and the change stays",
             result.startsWith("the Post was refused 1, the change is still there 1, nothing waits for Commit 1; the table holds [same]"), result);
    }
    // 3. columns named by words the language has a meaning of its own for:
    // one the database answers itself when it stands bare, one it refuses
    {
        const QString q = m_mysql ? "`" : "\"";
        const QString answered = m_oracle ? "USER" : "current_path", refused = m_oracle ? "DATE" : "offset";
        const QString a = q + answered + q, b = q + refused + q;
        otherSession(m_oracle ? "drop table " + table : "drop table if exists " + table);
        otherSession("create table " + table + (m_oracle ? " (ID number primary key, " + a + " varchar2(128), " + b + " varchar2(20))"
                                                         : " (id int primary key, " + a + " varchar(128), " + b + " varchar(20))"));
        otherChange("insert into " + table + " values (1, 'kept', 'day')");
        const QString holds = m_oracle ? "select listagg(ID || '=' || " + a + " || '/' || " + b + ", ' ') within group (order by ID) from " + table
                              : m_pg ? "select string_agg(id || '=' || coalesce(" + a + ", '') || '/' || coalesce(" + b + ", ''), ' ' order by id) from " + table
                                     : "select group_concat(concat(id, '=', ifnull(" + a + ", ''), '/', ifnull(" + b + ", '')) order by id separator ' ') from " + table;
        QStringList wrong, did;
        const auto posted = [&]()
        {
            data->save();
            wait(1500);
            waitQuiet(15);
            const QString heard = said();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            return heard;
        };
        // a new row with its key only, in the setting TOra comes with
        if (!shown(true))
            wrong << "a new row: the Data tab did not show the table";
        else
        {
            RecordForm form(data, grid);
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("id")));
            grid->addRecord();
            wait(300);
            const int draft = grid->currentIndex().row();
            grid->editModel()->setData(grid->editModel()->index(draft, form.column("id")), "2", Qt::EditRole);
            const QString heard = posted();
            const QString one = grid->editModel()->index(draft, form.column(answered)).data(Qt::EditRole).toString(),
                          two = grid->editModel()->index(draft, form.column(refused)).data(Qt::EditRole).toString();
            const QString stored = otherSession(holds);
            if (!heard.contains("1 added") || heard.contains("not found again") || one != two || stored != "1=kept/day 2=/")
                wrong << QString("a new row: the table holds [%1] (wanted 1=kept/day 2=/), the grid shows [%2] and [%3] for the two empty columns; said: %4")
                         .arg(stored, one, two, heard.left(140));
            else
                did << "a new row";
            settled();
        }
        // a copy, which the database makes from the row
        otherChange("delete from " + table + " where " + (m_oracle ? "ID" : "id") + " <> 1");
        if (!shown(false))
            wrong << "a copy: the Data tab did not show the table";
        else
        {
            RecordForm form(data, grid);
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("id")));
            grid->duplicateRecord();
            wait(500);
            const int copy = grid->currentIndex().row();
            grid->editModel()->setData(grid->editModel()->index(copy, form.column("id")), "3", Qt::EditRole);
            const QString heard = posted();
            const QString stored = otherSession(holds);
            if (stored != "1=kept/day 3=kept/day")
                wrong << QString("a copy: the table holds [%1] (wanted 1=kept/day 3=kept/day); said: %2").arg(stored, heard.left(140));
            else
                did << "a copy with Check Changes off";
            settled();
        }
        step(QString("Data tab: columns named %1 and %2, words the language has a meaning of its own for, are written and read as the columns: "
                     "a new row and a copy hold what the table was given").arg(answered, refused),
             wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    }
    otherSession(m_oracle ? "drop table " + table : "drop table if exists " + table);
}

// PostgreSQL: a table with a rule in place of its UPDATE that writes several
// rows of another table. The server counts the rule's rows for the change,
// which cannot be told from several rows under the changed row's key: the
// change is not made, and the line names both causes.
void toSmokeTest::ruleWritesRowsTest(toBrowser *browser)
{
    if (!m_pg)
        return;
    m_doing = "a rule that writes several rows";
    const QString table = "tora_rule_main", texts = "tora_rule_texts";
    const QString name = "Data tab, PostgreSQL: a change or a delete the database counts two rows for, on a table whose rule writes two rows "
                         "of another table, is not made, and the line names the rule beside the two rows under one key";
    toResultTableData *data = nullptr;
    // (the tab's transaction is ended first: the tables cannot be dropped under it)
    const auto gone = qScopeGuard([&]
    {
        if (data && data->hasUncommitted())
        {
            data->rollbackPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
        }
        if (data)
            data->cancelEdit();
        wait(500);
        waitQuiet(15);
        otherSession("drop table if exists " + table);
        otherSession("drop table if exists " + texts);
    });
    otherSession("drop table if exists " + table);
    otherSession("drop table if exists " + texts);
    QString made = otherSession("create table " + table + " (id int primary key, name varchar(20))");
    made += otherSession("create table " + texts + " (id int, lang varchar(2), name varchar(20))");
    made += otherSession("create rule tora_rule_upd as on update to " + table + " do instead update " + texts
                         + " set name = new.name where id = old.id");
    made += otherSession("create rule tora_rule_del as on delete to " + table + " do instead delete from " + texts + " where id = old.id");
    made += otherChange("insert into " + table + " values (1, 'one')");
    made += otherChange("insert into " + texts + " values (1, 'en', 'one'), (1, 'de', 'one')");
    const QString holds = "select (select string_agg(id || '=' || name, ' ' order by id) from " + table + ") || ' | ' || "
                          "(select coalesce(string_agg(id || '/' || lang || '=' || name, ' ' order by lang), 'none') from " + texts + ")";
    toResultTableViewEdit *grid = nullptr;
    browser->refresh();
    waitQuiet(15);
    if (made.contains("error") || !openData(browser, table, data, grid))
    {
        step(name, false, "the case was not set up, or the Data tab did not show the table; made: " + made.simplified().left(200));
        return;
    }
    const auto said = [&]()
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
    const auto posted = [&]()
    {
        data->save();
        wait(1500);
        waitQuiet(15);
        const QString heard = said();
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        return heard;
    };
    RecordForm form(data, grid);
    said();
    const bool typed = grid->editModel()->setData(grid->editModel()->index(0, form.column("name")), "two", Qt::EditRole);
    const QString first = posted();
    const QString changed = otherSession(holds);
    if (grid->editModel()->changed())
        data->cancelEdit();
    waitQuiet(15);
    grid->setCurrentIndex(grid->editModel()->index(0, form.column("name")));
    grid->selectionModel()->select(grid->currentIndex(), QItemSelectionModel::ClearAndSelect);
    grid->deleteRecord();
    wait(300);
    const QString second = posted();
    const QString after = otherSession(holds);
    step(name, typed && changed == "1=one | 1/de=one 1/en=one" && first.contains("a rule of the table") && !first.contains("updated")
         && after == changed && second.contains("a rule of the table") && !second.contains("deleted,"),
         QString("typed %1; after the change the tables hold [%2] (said: %3); after the delete [%4] (said: %5)")
         .arg(typed).arg(changed, first.left(140), after, second.left(200)));
}

// The assistant's key is compared by what a cell is. A NULL is named by
// null and an empty text by an empty text, not one by the other. A row is
// not named by a column of bytes: PostgreSQL shows the byte 41 as "41",
// which is also the bytes 34 31 read as characters, and such a row was
// taken for the other. (Oracle's key is the row's address, which the grid
// does not show; MySQL and MariaDB give readable bytes as a text, so the
// bytes there are ones that read as none.) And a key the assistant is told
// is the whole key: the first 80 characters of one may be all of another.
void toSmokeTest::assistantKeyKindsTest(toBrowser *browser)
{
    if (m_oracle)
        return;
    m_doing = "the assistant's key beside bytes and NULL";
    const QString table = "tora_bytes_key", plain = "tora_null_note", longer = "tora_long_key";
    const QString name = "Assistant, edit_grid_row: a row is not named by a column of bytes, whose shown form can stand for another row: "
                         "refused, and nothing is changed";
    const QString nulls = "Assistant, edit_grid_row: null in key names a NULL and an empty text names an empty text, not one the other";
    const QString whole = "Assistant, edit_grid_row: the key told for the row at a number is the whole key, not its first 80 characters, "
                          "which are another row's key here";
    otherSession("drop table if exists " + table);
    otherSession("drop table if exists " + plain);
    otherSession("drop table if exists " + longer);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QPointer<toAssistantSession> session;
    // (the tab's transaction is ended first: a table cannot be dropped under it)
    const auto settle = [&]
    {
        if (data && data->hasUncommitted())
        {
            data->rollbackPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
        }
        if (data && grid && grid->editModel() && grid->editModel()->changed())
            data->cancelEdit();
        wait(500);
        waitQuiet(15);
    };
    const auto gone = qScopeGuard([&]
    {
        delete session.data();
        settle();
        otherSession("drop table if exists " + table);
        otherSession("drop table if exists " + plain);
        otherSession("drop table if exists " + longer);
    });
    const QString first = m_pg ? "41" : "ff41", second = m_pg ? "3431" : "ff3431";
    const auto bytes = [&](const QString &hex) { return m_pg ? "decode('" + hex + "', 'hex')" : "x'" + hex + "'"; };
    QString made = otherSession("create table " + table + (m_pg ? " (id bytea primary key, name varchar(20))"
                                                              : " (id varbinary(16) primary key, name varchar(20))"));
    made += otherSession("create table " + plain + " (id int primary key, name varchar(20), note varchar(20))");
    otherChange("insert into " + table + " values (" + bytes(first) + ", 'one')");
    otherChange("insert into " + table + " values (" + bytes(second) + ", 'two')");
    otherChange("insert into " + plain + " values (1, 'one', null)");
    otherChange("insert into " + plain + " values (2, 'two', '')");
    made += otherSession("create table " + longer + " (id varchar(100) primary key, name varchar(20))");
    otherChange("insert into " + longer + " values ('" + QString(81, 'x') + "', 'long')");
    otherChange("insert into " + longer + " values ('" + QString(80, 'x') + "', 'short')");
    const QString holds = m_pg ? "select string_agg(encode(id, 'hex') || '=' || name, ' ' order by length(id)) from " + table
                               : "select group_concat(concat(lower(hex(id)), '=', name) order by length(id) separator ' ') from " + table;
    const QString holdsPlain = m_pg ? "select string_agg(id || '=' || name, ' ' order by id) from " + plain
                                    : "select group_concat(concat(id, '=', name) order by id separator ' ') from " + plain;
    session = new toAssistantSession(*m_connection, nullptr);
    const auto call = [&](const QJsonObject &input)
    {
        QJsonObject given;
        bool answered = false;
        waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() == 2; }, 15);
        if (const toAssistantTool *tool = toAssistantTools::find("edit_grid_row"))
            tool->run(input, *session, [&](const QJsonObject &answer) { given = answer; answered = true; });
        waitUntil([&] { return answered; }, 20);
        waitQuiet(15);
        return given;
    };
    const auto brief = [](const QJsonObject &answer) { return QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)).left(150); };
    browser->refresh();
    waitQuiet(15);

    // 1. a key of bytes, named as read_results shows it
    if (!openData(browser, table, data, grid))
    {
        step(name, false, "the Data tab did not show the table; made: " + made.simplified().left(120));
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2; }, 15);
    const toAssistantContext::Grid read = toAssistantGui::readGrid(browser, 10);
    int idAt = -1, nameAt = -1;
    for (int i = 0; i < read.columns.size(); ++i)
    {
        if (read.columns.at(i).compare("id", Qt::CaseInsensitive) == 0)
            idAt = i;
        if (read.columns.at(i).compare("name", Qt::CaseInsensitive) == 0)
            nameAt = i;
    }
    QString one;
    for (const QStringList &row : read.rows)
        if (idAt >= 0 && nameAt >= 0 && row.value(nameAt) == "one")
            one = row.value(idAt);
    const QJsonObject byBytes = call(QJsonObject { { "key", QJsonObject { { "id", one } } }, { "values", QJsonObject { { "name", "by the tool" } } } });
    // (nor is such a key told for the row at a number: it would be refused when given back)
    const QJsonObject byNumber = call(QJsonObject { { "row", 1 }, { "values", QJsonObject { { "name", "by the tool" } } } });
    const QJsonObject thereBytes = byNumber.value("row_at_that_number_now").toObject();
    const bool untold = byNumber.contains("error") && !thereBytes.contains("id") && !thereBytes.contains("ID") && thereBytes.contains(thereBytes.contains("NAME") ? "NAME" : "name");
    const bool clean = !grid->editModel()->changed() && !data->hasUncommitted();
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    settle();
    const QString after = otherSession(holds);
    step(name, !made.contains("error") && one == first && byBytes.value("error").toString().contains("holds bytes") && untold && clean
         && after == first + "=one " + second + "=two",
         QString("the table holds [%1] (read_results shows the first key as [%2]); named by it: %3; nothing typed or posted: %4; "
                 "the row at number 1 is told without its bytes: %5 (%6); made: %7")
         .arg(after, one, brief(byBytes)).arg(clean).arg(untold).arg(brief(byNumber).right(110), made.simplified().left(60)));

    // 2. NULL and the empty text, each named as itself
    if (!openData(browser, plain, data, grid))
    {
        step(nulls, false, "the Data tab did not show the second table");
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2; }, 15);
    const QJsonObject emptyForNull = call(QJsonObject { { "key", QJsonObject { { "id", "1" }, { "note", "" } } }, { "values", QJsonObject { { "name", "x" } } } });
    settle();
    const QJsonObject nullForEmpty = call(QJsonObject { { "key", QJsonObject { { "id", "2" }, { "note", QJsonValue() } } }, { "values", QJsonObject { { "name", "x" } } } });
    settle();
    const QJsonObject nullForNull = call(QJsonObject { { "key", QJsonObject { { "id", "1" }, { "note", QJsonValue() } } }, { "values", QJsonObject { { "name", "x" } } },
                                                        { "post", false } });
    const bool typed = grid->editModel()->changed();
    settle();
    const QString untouched = otherSession(holdsPlain);
    step(nulls, emptyForNull.value("error").toString().contains("no row") && nullForEmpty.value("error").toString().contains("no row")
         && !nullForNull.contains("error") && typed && untouched == "1=one 2=two",
         QString("an empty text for the NULL: %1; null for the empty text: %2; null for the NULL: %3 (typed into the row: %4); the table holds [%5]")
         .arg(brief(emptyForNull), brief(nullForEmpty), brief(nullForNull)).arg(typed).arg(untouched));

    // 2a. a value with no one text is refused, in values and in key: a list or an object would be typed as an
    // empty text, a number as the nearest one a JSON number holds (a long one with a fraction arrives as a whole
    // number). As an agent's call arrives, parsed.
    {
        const auto asked = [&](const char *json) { return call(QJsonDocument::fromJson(json).object()); };
        QStringList heard;
        bool refusedAll = true;
        for (const char *json : { R"({"key":{"id":"1"},"values":{"name":{"a":1}}})", R"({"key":{"id":"1"},"values":{"name":["a","b"]}})",
                                  R"({"key":{"id":"1"},"values":{"name":1.10}})", R"({"key":{"id":"1"},"values":{"name":12345678901234567890}})",
                                  R"({"key":{"id":"1"},"values":{"name":12345678901234567.89}})", R"({"key":{"id":"1"},"values":{"name":7}})",
                                  R"({"key":{"id":1.5},"values":{"name":"x"}})", R"({"key":{"id":1},"values":{"name":"x"}})",
                                  R"({"key":{"id":9007199254740993.0},"values":{"name":"x"}})",
                                  R"({"key":{"id":"1","name":["one"]},"values":{"name":"x"}})" })
        {
            const QJsonObject answer = asked(json);
            const bool refused = answer.value("error").toString().contains("as a text") && !grid->editModel()->changed() && !data->hasUncommitted();
            refusedAll = refusedAll && refused;
            if (!refused)
                heard << QString("%1: %2").arg(QString::fromLatin1(json), brief(answer));
            settle();
        }
        // the same as texts, and true as that word
        const QJsonObject texts = asked(R"({"key":{"id":"1"},"values":{"name":"7","note":true},"post":false})");
        const auto typedAt = [&](const char *column)
        {
            RecordForm cells(data, grid);
            for (int r = 0; r < grid->editModel()->rowCount(); ++r)
                if (grid->editModel()->data(grid->editModel()->index(r, cells.column("id")), Qt::EditRole).toString() == "1")
                    return grid->editModel()->data(grid->editModel()->index(r, cells.column(column)), Qt::EditRole).toString();
            return QString("no row 1");
        };
        const QString typedName = typedAt("name"), typedNote = typedAt("note");
        const bool seven = grid->editModel()->changed() && !texts.contains("error") && typedName == "7" && typedNote == "true";
        settle();
        const QString kept = otherSession(holdsPlain);
        step("Assistant, edit_grid_row: a value that has no one text is refused in values and in key (a list, an object, a number, "
             "which may arrive rounded); a text and true are typed as they are",
             refusedAll && seven && kept == "1=one 2=two",
             QString("%1; as texts: %2, the row then shows name [%3] and note [%4]; the table holds [%5]")
             .arg(heard.isEmpty() ? QString("all ten refused") : heard.join("; "), brief(texts), typedName, typedNote, kept));
    }

    // 3. a number alone is refused, and the key told for the row there is that row's whole key
    if (!openData(browser, longer, data, grid))
    {
        step(whole, false, "the Data tab did not show the third table");
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2; }, 15);
    RecordForm form(data, grid);
    int at = -1;
    for (int r = 0; r < grid->editModel()->rowCount(); ++r)
        if (grid->editModel()->data(grid->editModel()->index(r, form.column("name")), Qt::EditRole).toString() == "long")
            at = r;
    const QJsonObject numbered = call(QJsonObject { { "row", at + 1 }, { "values", QJsonObject { { "name", "x" } } } });
    const QJsonObject there = numbered.value("row_at_that_number_now").toObject();
    const QString told = there.value(there.contains("ID") ? "ID" : "id").toString();
    settle();
    step(whole, at >= 0 && numbered.contains("error") && told == QString(81, 'x'),
         QString("the row with the key of 81 characters stands at %1; told for that number: a key of %2 characters; the answer: %3")
         .arg(at + 1).arg(told.size()).arg(brief(numbered)));
}

void toSmokeTest::assistantLongValueTest(toBrowser *browser)
{
    // The reading tools give the start of a long value. What an agent has of
    // it is not the value: the answer says so, and neither is the cell
    // replaced by a changed copy of that start nor a row named by it.
    m_doing = "the assistant and a value longer than it is shown";
    const QString table = m_oracle ? "TORA_LONG_NOTE" : "tora_long_note", keyed = m_oracle ? "TORA_LONG_ID" : "tora_long_id";
    const QString said = "Assistant, read_results: a value longer than 2000 characters is given by its start, and the answer says so";
    const QString kept = "Assistant, edit_grid_row: a text that was shown in part is not replaced, by a changed copy of that part or by NULL; "
                         "the other cells of its row and a short text are changed as before";
    const QString named = "Assistant, edit_grid_row: a row is not named by a text as long as a cut one, which is another row's whole text here: "
                          "refused with both rows in the grid and with the long one out of it, and nothing is changed";
    const auto drop = [&](const QString &name)
    {
        otherSession(m_oracle ? "begin execute immediate 'drop table " + name + " purge'; exception when others then null; end;"
                              : "drop table if exists " + name);
    };
    drop(table);
    drop(keyed);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QPointer<toAssistantSession> session;
    // (the tab's transaction is ended first: a table cannot be dropped under it)
    const auto settle = [&]
    {
        if (data && data->hasUncommitted())
        {
            data->rollbackPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
        }
        if (data && grid && grid->editModel() && grid->editModel()->changed())
            data->cancelEdit();
        wait(500);
        waitQuiet(15);
    };
    const auto gone = qScopeGuard([&]
    {
        delete session.data();
        settle();
        drop(table);
        drop(keyed);
    });
    QString made = otherSession("create table " + table + " (id int primary key, name varchar(20), note varchar(4000))");
    otherChange("insert into " + table + " values (1, 'one', rpad('word ', 3000, 'word '))");
    otherChange("insert into " + table + " values (2, 'two', 'short')");
    // (MySQL, MariaDB: a key this long in an index, with one byte to a character)
    made += otherSession("create table " + keyed + " (id varchar(2100)" + (m_pg || m_oracle ? "" : " character set latin1") + " primary key, name varchar(20))");
    otherChange("insert into " + keyed + " values (rpad('x', 2001, 'x'), 'long')");
    otherChange("insert into " + keyed + " values (rpad('x', 2000, 'x'), 'short')");
    const QString holds = m_pg ? "select string_agg(id || '=' || name || '=' || length(note), ' ' order by id) from " + table
                          : m_oracle ? "select listagg(id || '=' || name || '=' || length(note), ' ') within group (order by id) from " + table
                          : "select group_concat(concat(id, '=', name, '=', char_length(note)) order by id separator ' ') from " + table;
    const QString holdsKeyed = m_pg ? "select string_agg(length(id) || '=' || name, ' ' order by length(id)) from " + keyed
                               : m_oracle ? "select listagg(length(id) || '=' || name, ' ') within group (order by length(id)) from " + keyed
                               : "select group_concat(concat(char_length(id), '=', name) order by char_length(id) separator ' ') from " + keyed;
    session = new toAssistantSession(*m_connection, nullptr);
    const auto ask = [&](const char *toolName, const QJsonObject &input)
    {
        QJsonObject given;
        bool answered = false;
        waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() == 2; }, 15);
        if (const toAssistantTool *tool = toAssistantTools::find(toolName))
            tool->run(input, *session, [&](const QJsonObject &answer) { given = answer; answered = true; });
        waitUntil([&] { return answered; }, 20);
        waitQuiet(15);
        return given;
    };
    const auto brief = [](const QJsonObject &answer) { return QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)).left(170); };
    // the cell of a column in the row whose first column named so holds a value, as read_results gave it
    const auto cellOf = [](const QJsonObject &read, const QString &where, const QString &is, const QString &column)
    {
        int whereAt = -1, columnAt = -1;
        const QJsonArray columns = read.value("columns").toArray();
        for (int i = 0; i < columns.size(); ++i)
        {
            if (columns.at(i).toString().compare(where, Qt::CaseInsensitive) == 0)
                whereAt = i;
            if (columns.at(i).toString().compare(column, Qt::CaseInsensitive) == 0)
                columnAt = i;
        }
        for (const QJsonValue &row : read.value("rows").toArray())
            if (whereAt >= 0 && columnAt >= 0 && row.toArray().at(whereAt).toString() == is)
                return row.toArray().at(columnAt).toString();
        return QString();
    };
    browser->refresh();
    waitQuiet(15);

    // 1. the long text as the agent gets it
    if (!openData(browser, table, data, grid))
    {
        step(said, false, "the Data tab did not show the table; made: " + made.simplified().left(160));
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2; }, 15);
    const QJsonObject read = ask("read_results", QJsonObject { { "max_rows", 10 } });
    const QString given = cellOf(read, "id", "1", "note");
    step(said, !made.contains("error") && given.size() == 2000 && read.value("long_values_cut").toBool(),
         QString("characters given of 3000: %1; long_values_cut: %2; made: %3")
         .arg(given.size()).arg(read.value("long_values_cut").toBool()).arg(made.simplified().left(120)));

    // 2. that start with a word corrected, as an agent would give it back
    QString corrected = given;
    corrected.replace(0, 4, "WORD");
    const QJsonObject byCopy = ask("edit_grid_row", QJsonObject { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "note", corrected } } } });
    const bool cleanCopy = !grid->editModel()->changed() && !data->hasUncommitted();
    settle();
    const QJsonObject byNull = ask("edit_grid_row", QJsonObject { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "note", QJsonValue() } } } });
    const bool cleanNull = !grid->editModel()->changed() && !data->hasUncommitted();
    settle();
    const QJsonObject beside = ask("edit_grid_row", QJsonObject { { "key", QJsonObject { { "id", "1" } } }, { "values", QJsonObject { { "name", "renamed" } } } });
    const QJsonObject shortOne = ask("edit_grid_row", QJsonObject { { "key", QJsonObject { { "id", "2" } } }, { "values", QJsonObject { { "note", "changed" } } } });
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    settle();
    const QString after = otherSession(holds);
    step(kept, byCopy.value("error").toString().contains("3000 characters") && cleanCopy && byNull.value("error").toString().contains("3000 characters")
         && cleanNull && beside.value("posted").toBool() && shortOne.value("posted").toBool() && after == "1=renamed=3000 2=two=7",
         QString("the table holds (id=name=length of the text) [%1]; the changed copy: %2 (nothing typed or posted: %3); NULL: %4 (%5); "
                 "the name beside it posted: %6; the short text posted: %7")
         .arg(after, brief(byCopy)).arg(cleanCopy).arg(brief(byNull).left(60)).arg(cleanNull)
         .arg(beside.value("posted").toBool()).arg(shortOne.value("posted").toBool()));

    // 3. a key of 2001 characters shows as 2000, which is the other row's key
    if (!openData(browser, keyed, data, grid))
    {
        step(named, false, "the Data tab did not show the second table; made: " + made.simplified().left(160));
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2; }, 15);
    const QJsonObject readKeyed = ask("read_results", QJsonObject { { "max_rows", 10 } });
    const QString shown = cellOf(readKeyed, "name", "long", "id");
    const QJsonObject byStart = ask("edit_grid_row", QJsonObject { { "key", QJsonObject { { "id", shown } } }, { "values", QJsonObject { { "name", "by the tool" } } } });
    const bool cleanKey = !grid->editModel()->changed() && !data->hasUncommitted();
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    settle();
    const QString afterKeyed = otherSession(holdsKeyed);
    // the long row is not among the grid's rows any more (as with a filter that keeps it out): what was shown for it still is no name
    otherChange("delete from " + keyed + " where name = 'long'");
    data->refreshWarn();
    waitQuiet(15);
    waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 1; }, 15);
    QJsonObject alone;
    bool answered = false;
    if (const toAssistantTool *tool = toAssistantTools::find("edit_grid_row"))
        tool->run(QJsonObject { { "key", QJsonObject { { "id", shown } } }, { "values", QJsonObject { { "name", "by the tool" } } } }, *session,
                  [&](const QJsonObject &answer) { alone = answer; answered = true; });
    waitUntil([&] { return answered; }, 20);
    waitQuiet(15);
    const bool cleanAlone = grid->editModel()->rowCount() == 1 && !grid->editModel()->changed() && !data->hasUncommitted();
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    settle();
    const QString afterAlone = otherSession(holdsKeyed);
    step(named, shown.size() == 2000 && byStart.value("error").toString().contains("exactly 2000") && cleanKey && afterKeyed == "2000=short 2001=long"
         && alone.value("error").toString().contains("exactly 2000") && cleanAlone && afterAlone == "2000=short",
         QString("the table holds (length of the key=name) [%1], then with the long row gone [%2]; the long row's key was shown with %3 characters; "
                 "named by them, both loaded: %4 (nothing typed or posted: %5); the short row alone loaded: %6 (%7); made: %8")
         .arg(afterKeyed, afterAlone).arg(shown.size()).arg(brief(byStart).left(70)).arg(cleanKey).arg(brief(alone).left(70)).arg(cleanAlone)
         .arg(made.simplified().left(60)));
}

// MySQL, MariaDB: the copy of a row whose key part is given NULL, where the
// server takes that (a trigger gives the part its value). MySQL tells
// nothing of the row it stored, so the copy is a row without a known key:
// it is not taken for a row with the source's value in that part, which
// another session may store before the copy is read back.
void toSmokeTest::copyNullKeyTest(toBrowser *browser)
{
    if (!m_mysql)
        return;
    m_doing = "a copy whose key part is given NULL";
    const QString table = "TORA_COPY_NULL_KEY";
    const QString name = "Data tab, a copy whose key part is given NULL and gets its value from a trigger: a row another session stores with "
                         "the source's value in that part, before the copy is read back, is not taken for the copy, and a change typed into "
                         "the copy afterward does not reach it";
    otherSession("drop table if exists " + table);
    toResultTableData *data = nullptr;
    // (the tab's transaction is ended first: the table cannot be dropped under it)
    const auto gone = qScopeGuard([&]
    {
        if (data && data->hasUncommitted())
        {
            data->rollbackPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
        }
        if (data)
            data->cancelEdit();
        // (a read in flight holds the table too)
        wait(500);
        waitQuiet(15);
        otherSession("drop table if exists " + table);
    });
    QString made = otherSession("create table " + table + " (a int not null, b int not null, note varchar(20), primary key (a, b))");
    made += otherSession("create trigger " + table + "_BI before insert on " + table + " for each row set new.b = ifnull(new.b, 9)");
    otherChange("insert into " + table + " values (1, 5, 'src')");
    const auto back = qScopeGuard([&] { toTestBarrier::open("post.readback"); });
    const QString holds = "select group_concat(concat(a, '/', b, '=', note) order by a, b separator ' ') from " + table;
    toResultTableViewEdit *grid = nullptr;
    browser->refresh();
    waitQuiet(15);
    if (!openData(browser, table, data, grid))
    {
        step(name, false, "the Data tab did not show the table; made: " + made.simplified().left(120));
        return;
    }
    QCheckBox *mark = data->findChild<QCheckBox*>("dataChangeMark");
    const auto said = [&]()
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
    const auto posted = [&]()
    {
        data->save();
        wait(1500);
        waitQuiet(15);
        return said();
    };
    RecordForm form(data, grid);
    if (mark)
        mark->setChecked(false);
    said();
    grid->setCurrentIndex(grid->editModel()->index(0, form.column("a")));
    grid->duplicateRecord();
    wait(500);
    const int copy = grid->currentIndex().row();
    const bool typed = grid->editModel()->setData(grid->editModel()->index(copy, form.column("a")), "2", Qt::EditRole)
                       && grid->editModel()->setData(grid->editModel()->index(copy, form.column("b")), QVariant(), Qt::EditRole);
    // The Post is held before it reads the copy back, and another session stores the row the copy would be with the
    // source's value in the part that was given NULL. A timer does it: the Post waits in a loop of its own, in which
    // the timer runs. (A Post reads what others have committed. Where the key is not known nothing is read back by
    // it, and the row is stored after the Post.)
    QString other = "not stored";
    bool held = false;
    QTimer watcher;
    watcher.setInterval(100);
    connect(&watcher, &QTimer::timeout, &watcher, [&]
    {
        if (held || !toTestBarrier::reached("post.readback"))
            return;
        held = true;
        other = otherChange("insert into " + table + " values (2, 5, 'other')");
        toTestBarrier::open("post.readback");
    });
    toTestBarrier::arm("post.readback");
    watcher.start();
    data->save();
    watcher.stop();
    toTestBarrier::open("post.readback");
    if (!held)
        other = otherChange("insert into " + table + " values (2, 5, 'other')");
    wait(1500);
    waitQuiet(15);
    const QString first = said();
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString stored = otherSession(holds);
    // (the table and its trigger are there, the sessions read committed rows, both cells were taken, and the copy is
    // stored with the trigger's value beside the other session's row)
    if (made.contains("error") || !typed || other.contains("error") || stored != "1/5=src 2/5=other 2/9=src")
    {
        step(name, false, QString("the case was not set up: made [%1], typed %2, the Post was held before its read-back %3, the other "
                                  "session's row [%4], the table holds [%5]; said: %6")
             .arg(made.simplified().left(200)).arg(typed).arg(held).arg(other.left(80), stored, first.left(160)));
        if (grid->editModel()->changed())
            data->cancelEdit();
        if (mark)
            mark->setChecked(true);
        return;
    }
    const bool again = grid->editModel()->setData(grid->editModel()->index(copy, form.column("note")), "mine", Qt::EditRole);
    const QString second = posted();
    if (data->hasUncommitted())
        data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    const QString after = otherSession(holds);
    if (grid->editModel()->changed())
        data->cancelEdit();
    waitQuiet(15);
    if (mark)
        mark->setChecked(true);
    // (the source and the other session's row as they were; the copy with the note or, where its key is not known, without)
    step(name, after == "1/5=src 2/5=other 2/9=mine" || after == "1/5=src 2/5=other 2/9=src",
         QString("after a note typed into the copy (taken %1) the table holds [%2] (said: %3); the Post was held before a read-back "
                 "by the key: %4 (0: the key is not known, the other row was stored after the Post); the copy was stored: [%5] (said: %6)")
         .arg(again).arg(after, second.left(100)).arg(held).arg(stored, first.left(90)));
}

// Two tables whose stored names differ only in what a name written into a
// statement may add or drop: the quote characters around it (PostgreSQL,
// MySQL, MariaDB), the case (Oracle). The one chosen is the one shown and
// changed, from the Schema Browser's list, from a list that opens a
// Describe window, and from the name typed in an editor.
void toSmokeTest::exactTablesTest(toBrowser *browser)
{
    m_doing = "exact table names";
    const QString plain = m_oracle ? "TORA_EXACT_TB" : "tora_exact_tb";
    // the second table's name as it is stored, and as it is written in SQL
    const QString twin = m_oracle ? "tora_exact_tb" : m_pg ? "\"tora_exact_tb\"" : "`tora_exact_tb`";
    const QString twinSql = m_oracle ? "\"tora_exact_tb\"" : m_pg ? "\"\"\"tora_exact_tb\"\"\"" : "```tora_exact_tb```";
    const QString name = QString("Tables %1 and %2 in one schema: the one chosen is the one shown and changed, in the Schema Browser's Data tab, "
                                 "in a Describe window opened for the stored name, and in one opened with F4 on the name typed in an editor")
                         .arg(plain, twin);
    const QString drop = m_oracle ? "drop table " : "drop table if exists ";
    otherSession(drop + plain);
    otherSession(drop + twinSql);
    const auto gone = qScopeGuard([&] { otherSession(drop + plain); otherSession(drop + twinSql); });
    const QString columns = m_oracle ? " (ID number primary key, NOTE varchar2(20))" : " (id int primary key, note varchar(20))";
    const QString made = otherSession("create table " + plain + columns) + otherSession("create table " + twinSql + columns);
    otherChange("insert into " + plain + " values (1, 'plain')");
    otherChange("insert into " + twinSql + " values (1, 'twin')");
    const auto holds = [&] { return otherSession("select note from " + plain) + "/" + otherSession("select note from " + twinSql); };
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    // the row of the list whose name is exactly this one, and its Data tab
    const auto chosen = [&](const QString &table)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        toAssistantGui::setControl(browser, "browserObjectType", "TABLE");
        waitQuiet(15);
        if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
            filter->setText(QString("*%1*").arg(QString(table).remove('"').remove('`')));
        wait(400);
        waitQuiet(15);
        QTableView *list = nullptr;
        waitUntil([&]
        {
            for (QTableView *view : browser->findChildren<QTableView*>())
                if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view))
                    for (int row = 0; row < view->model()->rowCount(); ++row)
                        if (!view->isRowHidden(row) && view->model()->index(row, 1).data().toString() == table)
                        {
                            view->setCurrentIndex(view->model()->index(row, 1));
                            view->selectRow(row);
                            list = view;
                            return true;
                        }
            return false;
        }, 20);
        if (!list)
            return QString("not in the list");
        waitQuiet(15);
        for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count() && tabs->isVisible(); ++i)
                if (tabs->tabText(i).remove('&') == "Data" && tabs->currentIndex() != i)
                {
                    tabs->setCurrentIndex(i);
                    waitQuiet(15);
                }
        data = nullptr;
        for (toResultTableData *each : browser->findChildren<toResultTableData*>())
            if (each->isVisible())
                data = each;
        grid = data ? data->findChild<toResultTableViewEdit*>() : nullptr;
        if (!grid)
            return QString("no Data tab");
        wait(1200);
        waitQuiet(15);
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 1; }, 10);
        if (!grid->editModel() || grid->editModel()->rowCount() != 1)
            return QString("no row");
        return grid->editModel()->index(0, RecordForm(data, grid).column("note")).data(Qt::EditRole).toString();
    };
    const auto windows = []()
    {
        QList<toDescribe*> all;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toDescribe *window = qobject_cast<toDescribe*>(top))
                if (window->isVisible())
                    all << window;
        return all;
    };
    // what the Data page of the Describe window that is open shows, and the window is closed
    const auto described = [&]()
    {
        QPointer<toDescribe> window;
        waitUntil([&]
        {
            const QList<toDescribe*> all = windows();
            window = all.isEmpty() ? nullptr : all.first();
            return !window.isNull();
        }, 15);
        waitQuiet(15);
        if (!window)
            return QString("no window");
        for (QTabWidget *tabs : window->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Data" && tabs->currentIndex() != i)
                    tabs->setCurrentIndex(i);
        toResultTableData *page = window->findChild<toResultTableData*>();
        toResultTableViewEdit *rows = page ? page->findChild<toResultTableViewEdit*>() : nullptr;
        QString shows = "no Data page";
        if (rows)
        {
            waitUntil([&] { return rows->editModel() && rows->editModel()->rowCount() == 1; }, 15);
            waitQuiet(15);
            shows = rows->editModel() && rows->editModel()->rowCount() == 1
                    ? rows->editModel()->index(0, RecordForm(page, rows).column("note")).data(Qt::EditRole).toString() : QString("no row");
        }
        window->close();
        wait(300);
        return shows;
    };
    QStringList wrong, did;
    if (made.contains("error", Qt::CaseInsensitive))
        wrong << "the two tables could not be made: " + made.simplified().left(160);
    browser->refresh();
    waitQuiet(15);
    // 1. the Schema Browser: the second table is shown, a cell typed there is its cell; then the first
    if (wrong.isEmpty())
    {
        const QString second = chosen(twin);
        QString heard;
        if (second == "twin")
        {
            const int note = RecordForm(data, grid).column("note");
            grid->setCurrentIndex(grid->editModel()->index(0, note));
            grid->editModel()->setData(grid->editModel()->index(0, note), "edited", Qt::EditRole);
            data->save();
            wait(1500);
            waitQuiet(15);
            heard = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
        }
        else if (data && data->hasUncommitted())
            data->rollbackPosted();
        const QString stored = holds();
        const QString first = chosen(plain);
        if (second != "twin" || stored != "plain/edited" || first != "plain")
            wrong << QString("Schema Browser: %1 chosen shows [%2] (wanted twin); after a cell typed there the tables hold [%3] (wanted plain/edited); "
                             "%4 chosen then shows [%5] (wanted plain); said: %6").arg(twin, second, stored, plain, first, heard.left(100));
        else
            did << "Schema Browser";
    }
    // 2. Describe for the stored name, as a list of objects opens it
    const QString schema = browser->schema();
    toConfiguration &configuration = toConfigurationNewSingle::Instance();
    const QVariant own = configuration.option(ToConfiguration::Worksheet::ToplevelDescribeBool);
    configuration.setOption(ToConfiguration::Worksheet::ToplevelDescribeBool, true);
    const auto asBefore = qScopeGuard([&] { configuration.setOption(ToConfiguration::Worksheet::ToplevelDescribeBool, own); });
    if (wrong.isEmpty())
    {
        for (toDescribe *left : windows())
            left->close();
        // (a table is described as one where the connection's list of objects knows it: told as a Schema Browser's list tells it)
        waitUntil([&] { return !m_connection->getCache().cacheRefreshRunning(); }, 60);
        for (const QString &table : { plain, twin })
            if (!m_connection->getCache().findEntry(toCache::ObjectRef(schema, table, schema)))
                m_connection->getCache().upsertEntry(new toCache::CacheEntry(schema, table, "TABLE", ""));
        const QString expected = holds().section('/', 1);
        toDescribe::open(*m_connection, m_window, toCache::ObjectRef(schema, twin, schema));
        const QString shows = described();
        if (shows != expected)
            wrong << QString("Describe for the stored name %1 shows [%2], the table holds [%3]").arg(twin, shows, expected);
        else
            did << "Describe for the stored name";
    }
    // 3. F4 on the name as it is typed
    if (wrong.isEmpty())
    {
        toWorksheet *sheet = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        waitQuiet(15);
        QString shows = "no SQL Editor";
        if (sheet)
        {
            const QString text = "select * from " + twinSql;
            sheet->editor()->setText(text);
            sheet->editor()->setCursorPosition(0, text.size() - 6);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            wait(300);
            shows = trigger(sheet, "Describe under cursor") ? described() : QString("Describe was not run");
            sheet->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
            wait(300);
        }
        const QString expected = holds().section('/', 1);
        if (shows != expected)
            wrong << QString("F4 on %1 shows [%2], the table holds [%3]").arg(twinSql, shows, expected);
        else
            did << "F4 on the typed name";
    }
    for (toDescribe *left : windows())
        left->close();
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->clear();
    step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));

    // 5. a name with blanks in it, between its quote characters, beside a table named as its first and its middle
    // word: the whole name is the name under the cursor, with a highlighter and with none
    {
        m_doing = "a quoted name under the cursor";
        const QString q = m_mysql ? "`" : "\"";
        const QString word = m_oracle ? "TORA_F4_WORD" : "tora_f4_word", longer = word + " " + word + " item", longerSql = q + longer + q;
        otherSession(drop + word);
        otherSession(drop + longerSql);
        const auto goneWords = qScopeGuard([&] { otherSession(drop + word); otherSession(drop + longerSql); });
        otherSession("create table " + word + columns);
        otherSession("create table " + longerSql + columns);
        otherChange("insert into " + word + " values (1, 'short')");
        otherChange("insert into " + longerSql + " values (1, 'long')");
        for (const QString &table : { word, longer })
            if (!m_connection->getCache().findEntry(toCache::ObjectRef(schema, table, schema)))
                m_connection->getCache().upsertEntry(new toCache::CacheEntry(schema, table, "TABLE", ""));
        toWorksheet *sheet = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        waitQuiet(15);
        // (what the function got wrong comes first: a step's line is cut short)
        QStringList shown, wrong;
        bool right = sheet != nullptr;
        const int before = sheet ? sheet->editor()->highlighter() : 0;
        // (before the name: two dashes in a block comment, a quote character in one, a comment and a text begun
        // on the line above with a quote character in them, and on MySQL two dashes that are no comment)
        QStringList lines { "select note from " + longerSql, "select /* -- */ note from " + longerSql,
                            "select /* " + q + " */ note from " + longerSql, "/* it's " + q + "\n*/ select note from " + longerSql,
                            "select '" + q + "\n' c, note from " + longerSql };
        if (m_mysql)
            lines << "select 3--2, note from " + longerSql;
        // each line with the cursor in the first word of the name and in the middle one
        for (int turn = 0; turn < 4 * lines.size(); ++turn)
        {
            const bool colors = turn < 2 * lines.size(), middle = turn % 2;
            if (!sheet)
                break;
            if (!colors)
                sheet->editor()->setHighlighter(toSqlText::None);
            for (toDescribe *left : windows())
                left->close();
            const QString text = lines.at((turn / 2) % lines.size());
            sheet->editor()->setText(text);
            const int column = text.section('\n', -1).size() - longerSql.size() + 4 + (middle ? word.size() + 1 : 0);
            sheet->editor()->setCursorPosition(text.count('\n'), column);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            wait(300);
            const QString shows = trigger(sheet, "Describe under cursor") ? described() : QString("Describe was not run");
            shown << QString("%1, %2 word, in [%3]: [%4]").arg(colors ? QString("with the highlighter") : QString("with no highlighter"),
                                                               middle ? QString("middle") : QString("first"), QString(text).replace('\n', "\\n"), shows);
            right = right && shows == "long";
        }
        // The function itself, for what needs no table: the owner before the dot is kept across a comment and a
        // line break, and with the cursor in a comment or a text there is no name. What stands together without a
        // blank is one word, so a name with a database link is not the local name; and what holds code of its
        // own (a hint, a comment the server runs, a dollar-quoted body) is read as code.
        if (sheet)
        {
            struct Case { QString text; int line, column; QString expected; };
            // (the cursor one character into the word)
            const auto in = [](const QString &text, const QString &word, const QString &expected)
            {
                const int at = text.indexOf(word) + 1;
                return Case { text, int(text.left(at).count('\n')), int(at - (text.lastIndexOf('\n', at - 1) + 1)), expected };
            };
            QList<Case> cases
            {
                { "select * from other.example", 0, 23, "other|example" },
                { "select * from other /* reason */ . example", 0, 38, "other|example" },
                { "select * from other. /* reason */ example", 0, 37, "other|example" },
                { "select * from other.\nexample", 1, 3, "other|example" },
                { "select * from other -- why\n.example", 1, 4, "other|example" },
                { "select * from other /* " + q + " */ . " + q + "an example" + q, 0, 39, "other|" + q + "an example" + q },
                { "select 1 /* example */", 0, 15, "|" },
                { "select 'example' x", 0, 11, "|" },
                { "select 1 -- example", 0, 19, "|" },
                { "/* one\nexample */ select 1", 1, 3, "|" },
                { "select 1 /* c */example", 0, 16, "|example" },
                { "select 1 /* c */ example", 0, 16, "|" },
                { "select 'x'example", 0, 10, "|example" },
                { "select 'x' example", 0, 10, "|" },
                in("select * from T@far_away", "T@", "|T@far_away"),
                in("select * from T@far_away", "far", "|T@far_away"),
                in("select * from other.T@far_away", "T@", "other|T@far_away"),
                in("select * from " + q + "T" + q + "@far_away", "T", "|" + q + "T" + q + "@far_away"),
                in("select * from db.2024_orders", "2024", "db|2024_orders"),
                in("select * from db.2024_orders", "orders", "db|2024_orders"),
                in("select * from db.1tab", "tab", "db|1tab"),
                in("select /*+ index(example ix) */ 1 from other.t", "example", "|example"),
                in("select --+ index(example ix)\n 1 from other.t", "example", "|example"),
                in("select /*+ index(example ix) */ 1 from other.t", "/*+", "|"),
            };
            // Oracle: the link behind a name belongs to it, whatever stands between; elsewhere there is no such thing
            for (const QString &between : { QString(" "), QString("/*rem*/"), QString("\n"), QString(" /* rem */ "), QString(" -- rem\n") })
                cases << in("select * from T" + between + "@far_away", "T", m_oracle ? "|T@far_away" : "|T")
                      << in("select * from other.T" + between + "@far_away", "T", m_oracle ? "other|T@far_away" : "other|T")
                      << in("select * from other.T" + between + "@far_away", "other", m_oracle ? "other|T@far_away" : "other|T");
            cases << in("select * from T @ far_away", "T", m_oracle ? "|T@far_away" : "|T")
                  << in("select * from T@ far_away", "T@", m_oracle ? "|T@far_away" : "|T@")
                  << in("select * from " + q + "T" + q + " /* rem */ @far_away", "T", m_oracle ? "|" + q + "T" + q + "@far_away" : "|" + q + "T" + q)
                  << in("select * from T;\n@far_away", "T", "|T")
                  // (with the cursor in the link, the same reference)
                  << in("select * from other.T @ far_away", "far", m_oracle ? "other|T@far_away" : "|far_away")
                  << in("select * from T @far_away", "far", m_oracle ? "|T@far_away" : "|@far_away")
                  << in("select * from T@ far_away", "far", m_oracle ? "|T@far_away" : "|far_away")
                  << in("select * from T;\n@far_away", "far", "|@far_away");
            if (m_mysql)
                cases << in("/*!40101 select * from other.example */", "example", "other|example")
                      << in("select 1 /*!40101 , n from other.example", "example", "other|example")
                      << in("/*!40101 select * from other.example */", "40101", "|");
            else if (!m_oracle)
                cases << in("do $$ begin perform 1 from other.example; end $$", "example", "other|example")
                      << in("create function f() returns int as $body$\nselect 1 from other.example", "example", "other|example")
                      << in("do $body$ begin perform 1 from other.example; end $body$", "body", "|")
                      << in("select $$other.example$$.t", ".t", "|t");
            for (int turn = 0; turn < 2 * cases.size(); ++turn)
            {
                const Case &one = cases.at(turn % cases.size());
                sheet->editor()->setHighlighter(turn < cases.size() ? toSqlText::HighlighterTypeEnum(before) : toSqlText::None);
                sheet->editor()->setText(one.text);
                sheet->editor()->setCursorPosition(one.line, one.column);
                toCache::ObjectRef found;
                sheet->editor()->tableAtCursor(found);
                const QString got = found.first + "|" + found.second;
                if (got != one.expected)
                {
                    right = false;
                    wrong << QString("%1 [%2] at %3:%4: [%5] for [%6]").arg(turn < cases.size() ? QString("colors") : QString("none"),
                                                                           QString(one.text).replace('\n', "\\n"))
                             .arg(one.line).arg(one.column).arg(got, one.expected);
                }
            }
            shown << QString("%1 lines asked of the function itself").arg(2 * cases.size());
        }
        if (sheet)
        {
            sheet->editor()->setHighlighter(toSqlText::HighlighterTypeEnum(before));
            sheet->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
            wait(300);
        }
        for (toDescribe *left : windows())
            left->close();
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        step(QString("Describe (F4) with the cursor inside a name between quote characters that has blanks in it shows that table (%1), "
                     "not the table named as the word under the cursor (%2); the owner before a dot is kept across a comment and a line break; "
                     "a word in a comment or a text is no name; a name with a database link behind it is one word, on Oracle also with a blank or a comment between the two; a hint, a comment "
                     "the server runs and a dollar-quoted body are read as code").arg(longerSql, word),
             right, sheet ? (wrong + shown).join("; ") : QString("no SQL Editor"));
    }

    // 4. a word typed without quotes is the name the database folds it to, beside a table of the word's own spelling
    if (m_mysql)
        return;
    m_doing = "typed table names";
    const QString folded = m_oracle ? "TORA_TYPED_MIX" : "tora_typed_mix", mixed = "Tora_Typed_Mix", mixedSql = "\"Tora_Typed_Mix\"";
    otherSession(drop + folded);
    otherSession(drop + mixedSql);
    const auto goneToo = qScopeGuard([&] { otherSession(drop + folded); otherSession(drop + mixedSql); });
    otherSession("create table " + folded + columns);
    otherSession("create table " + mixedSql + columns);
    otherChange("insert into " + folded + " values (1, 'folded')");
    otherChange("insert into " + mixedSql + " values (1, 'mixed')");
    browser->refresh();
    waitQuiet(15);
    waitUntil([&] { return !m_connection->getCache().cacheRefreshRunning(); }, 60);
    for (const QString &table : { folded, mixed })
        if (!m_connection->getCache().findEntry(toCache::ObjectRef(schema, table, schema)))
            m_connection->getCache().upsertEntry(new toCache::CacheEntry(schema, table, "TABLE", ""));
    QStringList shown;
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    // the word as typed, and the table it means
    QList<QPair<QString, QString> > cases = { { mixed, "folded" }, { mixedSql, "mixed" }, { mixed.toLower(), "folded" }, { mixed.toUpper(), "folded" } };
    // PostgreSQL: a capital letter beyond A to Z stays as it is in a word without quotes
    const QString capital = QString::fromUtf8("tora_typed_\xC3\x84pfel"), lower = QString::fromUtf8("tora_typed_\xC3\xA4pfel");
    const auto goneThree = qScopeGuard([&] { if (m_pg) { otherSession(drop + '"' + capital + '"'); otherSession(drop + '"' + lower + '"'); } });
    if (m_pg)
    {
        for (const QString &table : { capital, lower })
        {
            otherSession(drop + '"' + table + '"');
            otherSession("create table \"" + table + "\"" + columns);
            otherChange("insert into \"" + table + "\" values (1, '" + (table == capital ? "capital" : "small") + "')");
            if (!m_connection->getCache().findEntry(toCache::ObjectRef(schema, table, schema)))
                m_connection->getCache().upsertEntry(new toCache::CacheEntry(schema, table, "TABLE", ""));
        }
        cases << qMakePair(capital, QString("capital")) << qMakePair(lower, QString("small"));
    }
    bool right = sheet != nullptr;
    for (const QPair<QString, QString> &one : cases)
    {
        if (!sheet)
            break;
        for (toDescribe *left : windows())
            left->close();
        const QString text = "select * from " + one.first;
        sheet->editor()->setText(text);
        sheet->editor()->setCursorPosition(0, text.size() - 6);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        wait(300);
        const QString shows = trigger(sheet, "Describe under cursor") ? described() : QString("Describe was not run");
        shown << QString("%1 shows [%2]").arg(one.first, shows);
        right = right && shows == one.second;
    }
    if (sheet)
    {
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(300);
    }
    for (toDescribe *left : windows())
        left->close();
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    step(QString("Describe (F4) on a table's name typed without quotes shows the table the database reads the word as (%1), beside a table "
                 "named %2: only the name typed with its quotes is that one").arg(folded, mixedSql),
         right, sheet ? shown.join("; ") : QString("no SQL Editor"));
}

// "Check Changes": before a row is changed or deleted it is locked, counted
// and compared with what the grid read. A row somebody changed, deleted or
// gave another key is not changed or deleted, whichever cell was changed; a
// row nobody touched is, also when its neighbor was changed.
void toSmokeTest::changeCheckTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_check_changes" : "TORA_CHECK_CHANGES";
    m_doing = "check changes " + table;
    const QString made = m_oracle ? " (ID number primary key, NAME varchar2(20), CITY varchar2(20), QTY number(6,2))"
                                  : " (id int primary key, name varchar(20), city varchar(20), qty decimal(6,2))";
    otherSession("drop table " + table);
    otherSession("create table " + table + made);
    const QString holds = m_oracle ? "select listagg(ID || '=' || NAME || '/' || CITY || '/' || QTY, ' ') within group (order by ID, NAME) from " + table
                          : m_pg ? "select string_agg(id || '=' || name || '/' || city || '/' || qty, ' ' order by id, name) from " + table
                                 : "select group_concat(concat(id, '=', name, '/', city, '/', qty) order by id, name separator ' ') from " + table;
    // a quantity as the table shows it
    const auto qty = [&](const QString &whole, const QString &part = QString())
    {
        return m_oracle ? (part.isEmpty() ? whole : whole + "." + part) : whole + "." + (part + "00").left(2);
    };
    const auto said = [&]()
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
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    // One case: the table with its three rows, read by the grid; then what
    // somebody else does and commits; then what the user does and posts.
    const auto tried = [&](const QString &what, const QStringList &other, const std::function<void(RecordForm &)> &user, const QString &wanted,
                           const QString &says, bool check = true)
    {
        otherChange("delete from " + table);
        for (const char *row : { "1, 'Bob', 'Rome', 1", "2, 'Eve', 'Oslo', 2", "3, 'Ann', 'Bonn', 3" })
            otherChange("insert into " + table + " values (" + row + ")");
        browser->refresh();
        waitQuiet(15);
        if (!openData(browser, table, data, grid))
        {
            wrong << what + ": the Data tab did not open";
            return;
        }
        RecordForm form(data, grid);
        QCheckBox *mark = data->findChild<QCheckBox*>("dataChangeMark");
        if (!mark || mark->isHidden())
        {
            wrong << what + ": no Check Changes to be seen";
            return;
        }
        mark->setChecked(check);
        if (QAction *refresh = form.act("Refresh data"))
            refresh->trigger();
        wait(1200);
        waitQuiet(15);
        if (form.rowOf("NAME", "Bob") < 0 || form.rowOf("NAME", "Ann") < 0)
        {
            wrong << what + ": the rows are not in the grid";
            return;
        }
        said();
        for (const QString &each : other)
            otherChange(each);
        user(form);
        data->save();
        wait(1500);
        waitQuiet(15);
        const QString heard = said();
        // (a change that was refused goes first: Commit would post it again and commit nothing)
        if (data->hasUncommitted() && grid->editModel()->changed())
        {
            data->cancelEdit();
            waitQuiet(15);
        }
        if (data->hasUncommitted())
            data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        const QString after = otherSession(holds);
        if (after != wanted || (!says.isEmpty() && !heard.contains(says, Qt::CaseInsensitive)) || (says.isEmpty() && heard.contains("Nothing was posted")))
            wrong << QString("%1: the table holds [%2] (wanted [%3]), said: %4").arg(what, after, wanted, heard.left(170));
        data->cancelEdit();
        wait(500);
        said();
        mark->setChecked(true);
    };
    const auto set = [&](RecordForm &form, const QString &name, const QString &heading, const QString &value)
    {
        const int row = form.rowOf("NAME", name);
        grid->setCurrentIndex(grid->editModel()->index(row, form.column(heading)));
        grid->editModel()->setData(grid->editModel()->index(row, form.column(heading)), value, Qt::EditRole);
    };
    const auto del = [&](RecordForm &form, const QString &name)
    {
        grid->setCurrentIndex(grid->editModel()->index(form.rowOf("NAME", name), form.column("NAME")));
        grid->deleteRecord();
    };
    const QString bob = "1=Bob/Rome/" + qty("1"), eve = "2=Eve/Oslo/" + qty("2"), ann = "3=Ann/Bonn/" + qty("3");
    const auto rename = [&](RecordForm &form) { set(form, "Bob", "NAME", "Rob"); };
    tried("another cell of the row was changed", { "update " + table + " set CITY = 'Paris' where ID = 1" },
          rename, "1=Bob/Paris/" + qty("1") + " " + eve + " " + ann, "somebody changed it since (CITY)");
    tried("the same cell was changed", { "update " + table + " set NAME = 'Bill' where ID = 1" },
          rename, "1=Bill/Rome/" + qty("1") + " " + eve + " " + ann, "somebody changed it since (NAME)");
    tried("the row was deleted", { "delete from " + table + " where ID = 1" },
          rename, eve + " " + ann, "somebody deleted it");
    tried("a neighbor was changed, the row is changed", { "update " + table + " set CITY = 'Bergen' where ID = 2" },
          rename, "1=Rob/Rome/" + qty("1") + " 2=Eve/Bergen/" + qty("2") + " " + ann, QString());
    tried("a neighbor was changed, the row is deleted", { "update " + table + " set CITY = 'Bergen' where ID = 2" },
          [&](RecordForm &form) { del(form, "Ann"); }, bob + " 2=Eve/Bergen/" + qty("2"), QString());
    tried("the row was changed and is deleted", { "update " + table + " set CITY = 'Kiel' where ID = 3" },
          [&](RecordForm &form) { del(form, "Ann"); }, bob + " " + eve + " 3=Ann/Kiel/" + qty("3"), "somebody changed it since (CITY)");
    // two cells of one row in one post, the first typed in another form than it is stored
    tried("two cells of one row, nobody else", {},
          [&](RecordForm &form) { set(form, "Bob", "QTY", "01.50"); set(form, "Bob", "NAME", "Rob"); }, "1=Rob/Rome/" + qty("1", "5") + " " + eve + " " + ann, QString());
    // a cell changed and typed back while another change of the row waits: the row is as it was read
    tried("a cell typed back, another one changed", {},
          [&](RecordForm &form) { set(form, "Bob", "NAME", "Rob"); set(form, "Rob", "CITY", "Lima"); set(form, "Rob", "NAME", "Bob"); },
          "1=Bob/Lima/" + qty("1") + " " + eve + " " + ann, QString());
    // a number typed in another spelling is no change, and the row is still as it was read
    tried("a number typed in another spelling, another cell changed", {},
          [&](RecordForm &form) { set(form, "Bob", "ID", "01"); set(form, "Bob", "NAME", "Rob"); }, "1=Rob/Rome/" + qty("1") + " " + eve + " " + ann, QString());
    tried("a number typed in another spelling, the row deleted", {},
          [&](RecordForm &form) { set(form, "Ann", "ID", "003"); del(form, "Ann"); }, bob + " " + eve, QString());
    tried("a number changed and typed back in another spelling, another cell changed", {},
          [&](RecordForm &form) { set(form, "Eve", "ID", "9"); set(form, "Eve", "ID", "02"); set(form, "Eve", "CITY", "Kiel"); },
          bob + " 2=Eve/Kiel/" + qty("2") + " " + ann, QString());
    // the row was given another key: it is not changed under the new one unseen
    tried("the row was given another key", { "update " + table + " set ID = 9 where ID = 1" },
          rename, eve + " " + ann + " 9=Bob/Rome/" + qty("1"), "Nothing was posted");
    // its key is another row's now: that row is not changed and not deleted in its place
    const QStringList handedOn { "delete from " + table + " where ID = 1", "update " + table + " set ID = 1 where ID = 3" };
    tried("the key was given to another row, a change", handedOn, rename, "1=Ann/Bonn/" + qty("3") + " " + eve, "Nothing was posted");
    tried("the key was given to another row, a deletion", handedOn, [&](RecordForm &form) { del(form, "Bob"); }, "1=Ann/Bonn/" + qty("3") + " " + eve, "Nothing was posted");
    // posted and committed, then changed again: the row is as the tab itself left it
    tried("changed, committed and changed again", {}, [&](RecordForm &form)
    {
        rename(form);
        data->save();
        wait(800);
        waitQuiet(15);
        data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        set(form, "Rob", "CITY", "Lima");
    }, "1=Rob/Lima/" + qty("1") + " " + eve + " " + ann, QString());
    // switched off: the row is found by its key and written, whatever somebody did to its other cells
    tried("Check Changes off, another cell was changed", { "update " + table + " set CITY = 'Paris' where ID = 1" },
          rename, "1=Rob/Paris/" + qty("1") + " " + eve + " " + ann, QString(), false);
    tried("Check Changes off, the row was deleted", { "delete from " + table + " where ID = 1" },
          rename, eve + " " + ann, "somebody deleted it", false);
    // Somebody gave two columns each other's names since the grid read the
    // table. The row read back after a Post stands under the grid's headings:
    // each value under the name of its column, as the table holds it.
    {
        const QStringList crosswise { "alter table " + table + " rename column NAME to TORA_SWAP",
                                      "alter table " + table + " rename column CITY to NAME",
                                      "alter table " + table + " rename column TORA_SWAP to CITY" };
        QString under = "not read";
        tried("two columns were given each other's names", {}, [&](RecordForm &form)
        {
            for (const QString &each : crosswise)
                otherSession(each);
            rename(form);
            data->save();
            wait(1500);
            waitQuiet(15);
            const int row = form.rowOf("NAME", "Rob");
            under = row < 0 ? QString("no row with Rob under NAME")
                    : "NAME=Rob, CITY=" + grid->editModel()->data(grid->editModel()->index(row, form.column("CITY")), Qt::EditRole).toString();
        }, "1=Rob/Bob/" + qty("1") + " 2=Oslo/Eve/" + qty("2") + " 3=Bonn/Ann/" + qty("3"), QString(), false);
        if (under != "NAME=Rob, CITY=Bob")
            wrong << "two columns were given each other's names: the grid shows [" + under + "] where the table holds NAME=Rob, CITY=Bob";
        // (the names as the other cases have them)
        for (const QString &each : crosswise)
            otherSession(each);
    }
    // A column of the grid is gone from the table (it has another name now):
    // the row cannot be read back under the grid's headings. The database
    // says so, nothing is posted and the change stays; with the column back
    // it is posted.
    {
        QString gone = "not tried";
        tried("a column was given another name", {}, [&](RecordForm &form)
        {
            otherSession("alter table " + table + " rename column CITY to TORA_TOWN");
            rename(form);
            data->save();
            wait(1500);
            waitQuiet(15);
            const QString heard = said();
            gone = QString("the database named the column %1, the change is still there %2, nothing waits for Commit %3")
                   .arg(heard.contains("CITY", Qt::CaseInsensitive)).arg(grid->editModel()->changed()).arg(!data->hasUncommitted());
            if (!gone.startsWith("the database named the column 1"))
                gone += " [" + heard.left(120) + "]";
            // (a post that went through holds the table: it lets go before the name is put back)
            if (data->hasUncommitted())
            {
                data->rollbackPosted();
                waitUntil([&] { return !data->hasUncommitted(); }, 15);
                // (and has read its rows again: a read in flight holds the table too)
                wait(500);
                waitQuiet(15);
            }
            otherSession("alter table " + table + " rename column TORA_TOWN to CITY");
        }, "1=Rob/Rome/" + qty("1") + " " + eve + " " + ann, QString(), false);
        if (gone != "the database named the column 1, the change is still there 1, nothing waits for Commit 1")
            wrong << "a column was given another name: " + gone;
    }
    // somebody holds the row and commits while the Post waits for it: the row is compared as it is then
    {
        std::unique_ptr<toConnectionSubLoan> holder;
        QTimer letGo;
        letGo.setSingleShot(true);
        QString problem;
        connect(&letGo, &QTimer::timeout, m_window, [&]
        {
            try
            {
                if (holder)
                    (*holder)->commit();
            }
            catch (const QString &refused)
            {
                problem = refused;
            }
        });
        tried("somebody commits while the Post waits for the row", {}, [&](RecordForm &form)
        {
            try
            {
                holder.reset(new toConnectionSubLoan(*m_connection));
                toQuery change(*holder, "update " + table + " set CITY = 'Paris' where ID = 1", toQueryParams());
                change.eof();
            }
            catch (const QString &refused)
            {
                problem = refused;
            }
            rename(form);
            letGo.start(1500);
        }, "1=Bob/Paris/" + qty("1") + " " + eve + " " + ann, "somebody changed it since (CITY)");
        if (!problem.isEmpty())
            wrong << "somebody commits while the Post waits: the other session said " + problem.simplified().left(120);
        holder.reset();
    }
    // a key that is none any more: two rows under it, and neither is changed or deleted
    if (!m_oracle)
    {
        const QStringList doubled { m_pg ? "alter table " + table + " drop constraint " + table + "_pkey" : "alter table " + table + " drop primary key",
                                    "insert into " + table + " values (1, 'Dup', 'Rome', 1)" };
        const QString both = "1=Bob/Rome/" + qty("1") + " 1=Dup/Rome/" + qty("1") + " " + eve + " " + ann;
        tried("two rows under the key, a change", doubled, rename, both, "not told apart by its key");
        otherSession("drop table " + table);
        otherSession("create table " + table + made);
        tried("two rows under the key, a deletion", doubled, [&](RecordForm &form) { del(form, "Bob"); }, both, "not told apart by its key");
    }
    // Oracle: a row with a collection, which is not compared, is changed, changed again and deleted,
    // also in a table that keeps a mark of its own for each row
    for (const QString &kept : m_oracle ? QStringList { QString(), " rowdependencies" } : QStringList())
    {
        const QString longer = "TORA_CHECK_LONG";
        const QString what = kept.isEmpty() ? QString("a row with a collection") : QString("a row with a collection, ROWDEPENDENCIES");
        otherSession("drop table " + longer);
        otherSession("create table " + longer + " (ID number primary key, NAME varchar2(20), TAGS sys.odcivarchar2list)" + kept);
        otherChange("insert into " + longer + " values (1, 'Bob', sys.odcivarchar2list('a', 'b'))");
        otherChange("insert into " + longer + " values (2, 'Eve', sys.odcivarchar2list('c'))");
        const QString names = "select listagg(ID || '=' || NAME || '/' || (select count(*) from table(t.TAGS)), ' ') within group (order by ID) from " + longer + " t";
        browser->refresh();
        waitQuiet(15);
        toResultTableData *longData = nullptr;
        toResultTableViewEdit *longGrid = nullptr;
        if (!openData(browser, longer, longData, longGrid))
            wrong << what + ": the Data tab did not open";
        else
        {
            RecordForm form(longData, longGrid);
            waitUntil([&] { return longGrid->editModel() && form.rowOf("NAME", "Bob") >= 0; }, 15);
            said();
            const auto name = [&](const QString &from, const QString &to)
            {
                const int row = form.rowOf("NAME", from);
                const bool typed = row >= 0 && longGrid->editModel()->setData(longGrid->editModel()->index(row, form.column("NAME")), to, Qt::EditRole);
                longData->save();
                wait(1200);
                waitQuiet(15);
                return typed;
            };
            const bool first = name("Bob", "Rob");
            const QString heardFirst = said();
            const bool second = name("Rob", "Bert");
            const QString heardSecond = said();
            if (longData->hasUncommitted())
                longData->commitPosted();
            waitUntil([&] { return !longData->hasUncommitted(); }, 15);
            const bool third = name("Bert", "Ben");
            const QString heardThird = said();
            // (after the tab's own Commit a row with such a value is deleted only once the rows are read again)
            longData->refreshWarn();
            waitQuiet(15);
            waitUntil([&] { return longGrid->editModel() && form.rowOf("NAME", "Eve") >= 0; }, 15);
            said();
            longGrid->setCurrentIndex(longGrid->editModel()->index(form.rowOf("NAME", "Eve"), form.column("NAME")));
            longGrid->deleteRecord();
            wait(1200);
            waitQuiet(15);
            const QString heardDelete = said();
            if (longData->hasUncommitted())
                longData->commitPosted();
            waitUntil([&] { return !longData->hasUncommitted(); }, 15);
            waitQuiet(15);
            const QString after = otherSession(names);
            if (!first || !second || !third || after != "1=Ben/2" || (heardFirst + heardSecond + heardThird + heardDelete).contains("Nothing was posted"))
                wrong << QString("%9 (typed %1 %2 %3): the table holds [%4], said: %5 | %6 | %7 | %8")
                         .arg(first).arg(second).arg(third).arg(after, heardFirst.left(90), heardSecond.left(90), heardThird.left(90), heardDelete.left(90), what);
            if (longData->hasUncommitted())
                longData->rollbackPosted();
            longGrid->slotStop();
            wait(300);
        }
        otherSession("drop table " + longer);
    }
    step("Data tab, Check Changes: a row somebody changed, deleted or gave another key is not changed or deleted and the window names what changed, "
         "also when the other session commits while the Post waits; a key handed on to another row or shared by two changes neither; a row nobody "
         "touched is changed and deleted, also when its neighbor was changed, two cells of it in one post, a cell typed back beside one that "
         "was changed, a number typed in another spelling beside one, and again after a Commit; a row with a "
         "collection is changed and deleted, also in a table with ROWDEPENDENCIES; switched off, the row is written by its key",
         wrong.isEmpty(), wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (grid)
        grid->slotStop();
    wait(500);
    otherSession("drop table " + table);
}

void toSmokeTest::postReadsCommittedTest(toBrowser *browser)
{
    // A row is posted in the Data tab and waits for Commit. Meanwhile
    // somebody else changes other rows and commits. What the tab then reads,
    // checks and writes is the table as it is committed, and what it posted
    // first stays: judged by what another session finds after the Commit.
    const QString table = m_pg ? "tora_post_reads" : "TORA_POST_READS";
    m_doing = "post reads committed " + table;
    otherSession("drop table " + table);
    otherSession("create table " + table + (m_oracle ? " (ID number primary key, NAME varchar2(20), CITY varchar2(20))"
                                                     : " (id int primary key, name varchar(20), city varchar(20))"));
    const QString holds = m_oracle ? "select listagg(ID || '=' || NAME || '/' || CITY, ' ') within group (order by ID) from " + table
                          : m_pg ? "select string_agg(id || '=' || name || '/' || city, ' ' order by id) from " + table
                                 : "select group_concat(concat(id, '=', name, '/', city) order by id separator ' ') from " + table;
    const auto said = [&]()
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
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    const auto set = [&](RecordForm &form, const QString &name, const QString &heading, const QString &value)
    {
        const int row = form.rowOf("NAME", name);
        grid->setCurrentIndex(grid->editModel()->index(row, form.column(heading)));
        grid->editModel()->setData(grid->editModel()->index(row, form.column(heading)), value, Qt::EditRole);
    };
    // One case: the three rows; Bob is renamed and posted; then what
    // somebody else commits and what the user does after it; then Commit.
    const auto tried = [&](const QString &what, bool check, const std::function<void(RecordForm &)> &then, const QString &wanted, const QString &says)
    {
        otherChange("delete from " + table);
        for (const char *row : { "1, 'Bob', 'Rome'", "2, 'Eve', 'Oslo'", "3, 'Ann', 'Bonn'" })
            otherChange("insert into " + table + " values (" + row + ")");
        browser->refresh();
        waitQuiet(15);
        if (!openData(browser, table, data, grid))
        {
            wrong << what + ": the Data tab did not open";
            return;
        }
        RecordForm form(data, grid);
        QCheckBox *mark = data->findChild<QCheckBox*>("dataChangeMark");
        if (!mark || mark->isHidden())
        {
            wrong << what + ": no Check Changes to be seen";
            return;
        }
        mark->setChecked(check);
        if (QAction *refresh = form.act("Refresh data"))
            refresh->trigger();
        wait(1200);
        waitQuiet(15);
        if (form.rowOf("NAME", "Bob") < 0 || form.rowOf("NAME", "Ann") < 0)
        {
            wrong << what + ": the rows are not in the grid";
            return;
        }
        said();
        set(form, "Bob", "NAME", "Rob");
        data->save();
        wait(1500);
        waitQuiet(15);
        if (!data->hasUncommitted() || grid->editModel()->changed())
            wrong << what + ": the first row was not posted, said: " + said().left(150);
        else
        {
            said();
            then(form);
            data->save();
            wait(1500);
            waitQuiet(15);
            const QString heard = said();
            // (a change that was refused goes first: Commit would post it again and commit nothing)
            if (data->hasUncommitted() && grid->editModel()->changed())
            {
                data->cancelEdit();
                waitQuiet(15);
            }
            if (data->hasUncommitted())
                data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
            const QString after = otherSession(holds);
            if (after != wanted || (!says.isEmpty() && !heard.contains(says, Qt::CaseInsensitive)) || (says.isEmpty() && heard.contains("Nothing was posted")))
                wrong << QString("%1: the table holds [%2] (wanted [%3]), said: %4").arg(what, after, wanted, heard.left(170));
        }
        data->cancelEdit();
        if (data->hasUncommitted())
            data->rollbackPosted();
        wait(500);
        said();
        mark->setChecked(true);
    };
    const QString rob = "1=Rob/Rome", eve = "2=Eve/Oslo", ann = "3=Ann/Bonn";
    const auto bergen = [&] { otherChange("update " + table + " set CITY = 'Bergen' where ID = 2"); };
    tried("a row somebody changed since is changed, Check Changes off", false,
          [&](RecordForm &form) { bergen(); set(form, "Eve", "NAME", "Eva"); }, rob + " 2=Eva/Bergen " + ann, QString());
    tried("a row somebody changed since is changed", true,
          [&](RecordForm &form) { bergen(); set(form, "Eve", "NAME", "Eva"); }, rob + " 2=Eve/Bergen " + ann, "somebody changed it since (CITY)");
    tried("a row somebody changed since is deleted, Check Changes off", false, [&](RecordForm &form)
    {
        otherChange("update " + table + " set CITY = 'Kiel' where ID = 3");
        grid->setCurrentIndex(grid->editModel()->index(form.rowOf("NAME", "Ann"), form.column("NAME")));
        grid->deleteRecord();
    }, rob + " " + eve, QString());
    // Refresh while the posted row waits: the grid shows it, and beside it what is committed now
    const auto refreshed = [&](RecordForm &form)
    {
        otherChange("update " + table + " set CITY = 'Kiel' where ID = 3");
        otherChange("insert into " + table + " values (4, 'Dan', 'Lund')");
        if (QAction *refresh = form.act("Refresh data"))
            refresh->trigger();
        wait(1200);
        waitQuiet(15);
        return QString("posted row shown: %1; the changed row as it is now: %2; the new row: %3")
               .arg(form.rowOf("NAME", "Rob") >= 0).arg(form.rowOf("CITY", "Kiel") >= 0).arg(form.rowOf("NAME", "Dan") >= 0);
    };
    const QString all = rob + " " + eve + " 3=Ann/Kiel 4=Dan/Lund";
    tried("Refresh while a posted row waits", true, [&](RecordForm &form)
    {
        const QString shows = refreshed(form);
        if (shows != "posted row shown: 1; the changed row as it is now: 1; the new row: 1")
            wrong << "Refresh while a posted row waits: " + shows;
    }, all, QString());
    if (!m_oracle && !m_pg)
    {
        // What was set was the tab's transaction, not its session: the
        // sessions of the pool (the tab's is one of them again) read as the
        // server opened them. Judged where that is REPEATABLE READ: a
        // session that has read the table does not see a row committed since.
        QStringList counts;
        try
        {
            std::vector<std::unique_ptr<toConnectionSubLoan>> lent;
            const auto ask = [&](toConnectionSubLoan &session, const QString &sql)
            {
                toQuery query(session, sql, toQueryParams());
                const QString value = query.eof() ? QString("(none)") : (QString) query.readValue();
                while (!query.eof())
                    query.readValue();
                return value;
            };
            bool repeatable = true;
            for (int i = 0; i < 4; i++)
            {
                lent.emplace_back(new toConnectionSubLoan(*m_connection));
                repeatable = repeatable && ask(*lent.back(), "select @@session.transaction_isolation").compare("REPEATABLE-READ", Qt::CaseInsensitive) == 0;
            }
            if (repeatable)
            {
                for (auto &session : lent)
                    counts << ask(*session, "select count(*) from " + table);
                otherChange("insert into " + table + " values (5, 'Kim', 'Graz')");
                for (auto &session : lent)
                    counts << ask(*session, "select count(*) from " + table);
                if (counts != QStringList { "4", "4", "4", "4", "4", "4", "4", "4" })
                    wrong << "after the Commit a session of the pool sees a row committed since its first read (counts " + counts.join(" ") + ")";
                // The server writes its binary log as statements (said to the
                // session by the test): there the level is left as it is, and a
                // Post works as it did, on the picture of the tab's first read.
                lent.clear();
                qputenv("TORA_TEST_MYSQL_LOG_STATEMENTS", "1");
                tried("the binary log is written as statements", true, [&](RecordForm &form)
                {
                    const QString shows = refreshed(form);
                    if (shows != "posted row shown: 1; the changed row as it is now: 0; the new row: 0")
                        wrong << "the binary log is written as statements, Refresh while a posted row waits: " + shows;
                }, all, QString());
                qunsetenv("TORA_TEST_MYSQL_LOG_STATEMENTS");
            }
        }
        catch (const QString &refused)
        {
            qunsetenv("TORA_TEST_MYSQL_LOG_STATEMENTS");
            wrong << "the sessions of the pool after the Commit: " + refused.simplified().left(150);
        }
    }
    step("Data tab: while a posted row waits for Commit, the tab reads what somebody else has committed since: a row changed there is changed "
         "and deleted here and the posted row stays, Check Changes names what was changed, and Refresh shows the rows as they are now; "
         "MySQL and MariaDB: the sessions of the pool read as before, and with the binary log written as statements the level is left alone",
         wrong.isEmpty(), wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (grid)
        grid->slotStop();
    wait(500);
    otherSession("drop table " + table);
}

// Keys changed and posted, then rolled back: the view stood on a row whose
// new key is another row's key again. It shows its own row, and what is
// typed then is that row's.
void toSmokeTest::recordKeyBackTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_key_back" : "TORA_KEY_BACK";
    m_doing = "key back " + table;
    otherSession("drop table " + table);
    otherSession("create table " + table + (m_oracle ? " (ID number primary key, NAME varchar2(20))" : m_pg ? " (id int primary key, name varchar(20))"
                                                                                                         : " (ID int primary key, NAME varchar(20))"));
    for (const char *row : { "1, 'Ann'", "2, 'Bob'", "3, 'Cid'" })
        otherChange("insert into " + table + " values (" + row + ")");
    const QString holds = m_oracle ? "select listagg(ID || '=' || NAME, ' ') within group (order by ID) from " + table
                          : m_pg ? "select string_agg(id || '=' || name, ' ' order by id) from " + table
                                 : "select group_concat(concat(ID, '=', NAME) order by ID separator ' ') from " + table;
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    QString shows = "nothing";
    if (!openData(browser, table, data, grid))
        wrong << "the Data tab did not open";
    else
    {
        RecordForm form(data, grid);
        QAction *post = form.act("Post"), *commit = form.act("Commit the rows posted here"), *rollback = form.act("Roll back the rows posted here");
        const toResultRecord *shown = data->findChild<toResultRecord*>();
        const int bob = form.rowOf("name", "Bob"), cid = form.rowOf("name", "Cid");
        if (!post || !commit || !rollback || !shown || bob < 0 || cid < 0)
            wrong << "no Post, Commit or Rollback, or the rows are not in the grid";
        else
        {
            const bool keyed = grid->editModel()->setData(grid->editModel()->index(cid, form.column("id")), "99", Qt::EditRole)
                               && grid->editModel()->setData(grid->editModel()->index(bob, form.column("id")), "3", Qt::EditRole);
            post->trigger();
            const bool posted = waitUntil([&] { return data->hasUncommitted(); }, 15);
            waitQuiet(15);
            const bool viewed = form.show("name", "Bob");
            wait(300);
            rollback->trigger();
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            wait(1500);
            waitQuiet(15);
            shows = shown->row() < 0 ? "no row: " + shown->note().left(80)
                    : grid->editModel()->index(shown->row(), form.column("name")).data(Qt::EditRole).toString();
            // what is typed now belongs to the row the view shows
            if (shown->row() >= 0)
            {
                form.typeLine("name", "Zed");
                wait(300);
                post->trigger();
                waitUntil([&] { return data->hasUncommitted(); }, 15);
                commit->trigger();
                waitUntil([&] { return !data->hasUncommitted(); }, 15);
                waitQuiet(15);
            }
            if (!keyed || !posted || !viewed)
                wrong << QString("keys changed %1, posted %2, the view opened %3").arg(keyed).arg(posted).arg(viewed);
            form.single->setChecked(false);
            wait(300);
        }
    }
    const QString after = otherSession(holds);
    step("Data tab, single record view: after keys were changed, posted and rolled back the view shows the row it stood on, not the row "
         "that has that key again, and what is typed then is stored in it",
         wrong.isEmpty() && shows == "Bob" && after == "1=Ann 2=Zed 3=Cid",
         QString("after the rollback the view shows [%1]; the table holds [%2]").arg(shows, after) + (wrong.isEmpty() ? QString() : " | " + wrong.join(" | ")));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    if (grid)
        grid->slotStop();
    wait(500);
    otherSession("drop table " + table);
}

// A table or a view without a key: when the rows are read again the single
// record view stays at the row's place and says that it is the place; with
// fewer rows than that it shows none and says why.
void toSmokeTest::recordNoKeyTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_no_key" : "TORA_NO_KEY", view = m_pg ? "tora_no_key_v" : "TORA_NO_KEY_V";
    m_doing = "no key " + table;
    otherSession("drop view " + view);
    otherSession("drop table " + table);
    otherSession("create table " + table + (m_oracle ? " (ID number, NOTE varchar2(20))" : m_pg ? " (id int, note varchar(20))" : " (ID int, NOTE varchar(20))"));
    // (Oracle knows a table's rows by their ROWID: there it is a view that has no key)
    otherSession("create view " + view + " as select id, note from " + table + " union all select id, note from " + table + " where 1 = 0");
    for (const char *row : { "1, 'one'", "2, 'two'", "3, 'three'" })
        otherChange("insert into " + table + " values (" + row + ")");
    // (the list that is to have it is read again: a step before may have opened it)
    toAssistantGui::setControl(browser, "browserObjectType", m_oracle ? "Views" : "Tables");
    waitQuiet(15);
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    if (!openData(browser, m_oracle ? view : table, data, grid, m_oracle ? "Views" : "Tables"))
        wrong << "the Data tab did not open";
    else
    {
        RecordForm form(data, grid);
        QAction *refresh = form.act("Refresh data");
        const toResultRecord *shown = data->findChild<toResultRecord*>();
        const auto said = [&]()
        {
            const QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage().simplified() : QString();
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            return text;
        };
        const auto again = [&]()
        {
            said();
            refresh->trigger();
            wait(1500);
            waitQuiet(15);
        };
        const auto note = [&]() { return shown->row() < 0 ? QString("no row") : grid->editModel()->index(shown->row(), form.column("note")).data(Qt::EditRole).toString(); };
        if (!refresh || !shown || !form.show("note", "two"))
            wrong << "no Refresh, or the single record view did not show the row";
        else
        {
            wait(300);
            again();
            QString heard = said();
            if (note() != "two" || !heard.contains("no key to find a row by: the view stays at row 2"))
                wrong << QString("the rows read again: the view shows [%1], said: %2 | note: %3").arg(note(), heard.left(120), shown->note().left(90));
            // another row at that place
            otherChange("delete from " + table + " where id = 1");
            again();
            heard = said();
            if (note() == "no row" || !heard.contains("Another row may stand there now"))
                wrong << QString("with the first row gone: the view shows [%1], said: %2").arg(note(), heard.left(120));
            // fewer rows than the place
            otherChange("delete from " + table + " where id = 3");
            again();
            heard = said();
            if (note() != "no row" || !shown->note().contains("fewer rows now") || !heard.contains("fewer rows now"))
                wrong << QString("with one row left: the view shows [%1], its note: [%2], said: %3").arg(note(), shown->note().left(90), heard.left(90));
            form.single->setChecked(false);
            wait(300);
        }
    }
    step("Data tab, single record view: in a table or view without a key the view stays at the row's place when the rows are read again and "
         "says that it is the place; with fewer rows it shows none and says why", wrong.isEmpty(), wrong.join(" | "));
    if (grid)
        grid->slotStop();
    wait(500);
    // (the steps that follow refresh the page of tables)
    toAssistantGui::setControl(browser, "browserObjectType", "Tables");
    waitQuiet(15);
    otherSession("drop view " + view);
    otherSession("drop table " + table);
}

// Commit and Rollback while the grid still reads rows: the tab ends its own
// reading with them, and nothing then says that changes still wait.
void toSmokeTest::commitWhileReadingTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_commit_reads" : "TORA_COMMIT_READS";
    m_doing = "commit while reading " + table;
    otherSession("drop table " + table);
    otherSession("create table " + table + (m_oracle ? " (ID number primary key, NOTE varchar2(20))" : m_pg ? " (id int primary key, note varchar(20))"
                                                                                                         : " (ID int primary key, NOTE varchar(20))"));
    // enough rows that their reading takes more than one go of the reader
    otherChange(m_oracle ? "insert into " + table + " select level, 'n' || level from dual connect by level <= 200000"
                : m_pg ? "insert into " + table + " select g, 'n' || g from generate_series(1, 200000) g"
                       : "insert into " + table + " with recursive s (n) as (select 1 union all select n + 1 from s where n < 500) "
                         "select (a.n - 1) * 500 + b.n, concat('n', (a.n - 1) * 500 + b.n) from s a, s b where a.n <= 400");
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong;
    if (!openData(browser, table, data, grid))
        wrong << "the Data tab did not open";
    else
    {
        RecordForm form(data, grid);
        QAction *post = form.act("Post"), *commit = form.act("Commit the rows posted here"), *rollback = form.act("Roll back the rows posted here");
        if (!post || !commit || !rollback)
            wrong << "no Post, Commit or Rollback";
        else
            for (const bool commits : { true, false })
            {
                waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() > 0; }, 15);
                waitQuiet(15);
                // the first row shown, whichever it is (PostgreSQL puts a changed row last)
                const int rows = grid->editModel() ? grid->editModel()->rowCount() : -1;
                const QString id = rows > 0 ? grid->editModel()->index(0, form.column("id")).data(Qt::EditRole).toString() : QString();
                const QString before = id.isEmpty() ? QString() : otherSession("select note from " + table + " where id = " + id);
                const QString typed = commits ? "kept" : "dropped";
                const bool set = rows > 0 && grid->editModel()->setData(grid->editModel()->index(0, form.column("note")), typed, Qt::EditRole);
                post->trigger();
                const bool posted = waitUntil([&] { return data->hasUncommitted(); }, 15);
                // the rows are read again, in the session that holds the posted row, and the reading is held behind its first rows
                toTestBarrier::arm("fetch.slice");
                auto release = qScopeGuard([] { toTestBarrier::open("fetch.slice"); });
                if (QAction *refresh = form.act("Refresh data"))
                    refresh->trigger();
                // (PostgreSQL reads on to the end of the rows; the others stop behind what the grid asked for)
                const bool reading = waitUntil([] { return toTestBarrier::reached("fetch.slice"); }, m_pg ? 15 : 3) || !m_pg;
                waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() > 0; }, 15);
                QStringList heard;
                QMetaObject::Connection hears;
                if (m_window && m_window->statusBar())
                {
                    m_window->statusBar()->clearMessage();
                    hears = connect(m_window->statusBar(), &QStatusBar::messageChanged, this, [&heard](const QString &text)
                    {
                        if (!text.simplified().isEmpty())
                            heard << text.simplified();
                    });
                }
                (commits ? commit : rollback)->trigger();
                toTestBarrier::open("fetch.slice");
                waitUntil([&] { return !data->hasUncommitted(); }, 15);
                wait(2500);
                waitQuiet(15);
                disconnect(hears);
                const QString wanted = commits ? "Committed the rows posted to" : "Rolled back the rows posted to";
                const QString holds = id.isEmpty() ? QString() : otherSession("select note from " + table + " where id = " + id);
                const bool waits = heard.join(' ').contains("still wait");
                if (!set || !posted || !reading || !heard.join(' ').contains(wanted) || waits || holds != (commits ? typed : before))
                    wrong << QString("%1: typed %2, posted %3, reading %4, row %5 [%6] now [%7], said: %8")
                             .arg(commits ? "Commit" : "Rollback").arg(set).arg(posted).arg(reading).arg(id, before, holds, "\"" + heard.join("\", \"").left(170) + "\"");
            }
    }
    step("Data tab: Commit and Rollback while the grid still reads rows: the status line says what was committed or rolled back, and "
         "nothing says that changes still wait", wrong.isEmpty(), wrong.join(" | "));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    // (a reading that is not at its end keeps the table from being dropped on MySQL)
    if (grid)
        grid->slotStop();
    wait(1500);
    otherSession("drop table " + table);
}

void toSmokeTest::editTypesTest(toBrowser *browser)
{
    // MySQL and PostgreSQL. PostgreSQL: the key from an identity column
    // (GENERATED ALWAYS refuses a value), a mixed-case name, boolean, jsonb
    const QString table = m_pg ? "tora_edit_types" : "TORA_EDIT_TYPES";
    // a name as the database wants it quoted
    const auto q = [&](const QString &n) { return m_pg ? "\"" + n + "\"" : "`" + n + "`"; };
    m_doing = "edit " + table;
    otherSession("drop table if exists " + table);
    const QString made = otherSession(m_pg
        ? "create table " + table + " (id int generated always as identity primary key, \"order\" varchar(40), \"my col\" varchar(40),"
          " d date, ts timestamp, amount numeric(10,2), note text, \"Flag\" boolean, doc jsonb)"
        : "create table " + table + " (id int auto_increment primary key, `order` varchar(40), `my col` varchar(40),"
          " d date, ts datetime, amount decimal(10,2), note text, b8 bit(8), b1 bit(1))");
    try
    {
        // one session for the row and its commit: a session given back to the pool rolls back
        toConnectionSubLoan session(*m_connection);
        toQuery insert(session, "insert into " + table + " (" + q("order") + ", " + q("my col") + ", d, ts, amount, note)"
                       " values ('first', 'a', '2026-01-02', '2026-01-02 03:04:05', 1.50, 'n')", toQueryParams());
        insert.eof();
        session->commit();
    }
    catch (const QString &problem)
    {
        step("edit types: make the table " + table, false, problem);
        otherSession("drop table " + table);
        return;
    }
    if (otherSession("select count(*) from " + table) != "1")
    {
        step("edit types: make the table " + table, false, made);
        return;
    }
    // the browser's lists come from its cache: read them again for the new table
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        otherSession("drop table " + table);
        return;
    }
    const auto column = [&](const QString &heading)
    {
        for (int c = 0; c < grid->editModel()->columnCount(); ++c)
            if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString() == heading)
                return c;
        return -1;
    };
    const auto set = [&](int row, const QString &heading, const QString &text)
    {
        grid->setCurrentIndex(grid->editModel()->index(row, column(heading)));
        return grid->editModel()->setData(grid->editModel()->index(row, column(heading)), text, Qt::EditRole);
    };
    const auto post = [&]()
    {
        data->save();
        waitUntil([&] { return !grid->editModel()->changed(); }, 15);
        const bool posted = !grid->editModel()->changed();
        data->commitPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
        return posted && !data->hasUncommitted();
    };
    const auto log = [&]()
    {
        QPlainTextEdit *logging = data->findChild<QPlainTextEdit*>("Logging");
        return logging ? logging->toPlainText().right(300).simplified() : QString();
    };
    const QString one = "select %1 from " + table + " where id = 1";

    // names that are a reserved word and have a space; a quote and a backslash
    const QString tricky = "it's a \\ test";
    // the main window's Commit: grey with nothing to commit, lit by a row
    // in edit (Commit posts it first), and grey again after the commit, also
    // once the File menu was opened (which lit it for any open connection)
    QAction *mainCommit = nullptr;
    QMenu *fileMenu = nullptr;
    for (QWidget *widget : QApplication::allWidgets())
        if (QMenu *menu = qobject_cast<QMenu*>(widget))
            for (QAction *action : menu->actions())
                if (action->text().remove('&') == "Commit Connection")
                {
                    mainCommit = action;
                    fileMenu = menu;
                }
    const auto openFileMenu = [&]()
    {
        if (fileMenu)
            emit fileMenu->aboutToShow();
    };
    openFileMenu();
    const bool greyBefore = mainCommit && !mainCommit->isEnabled();
    bool ok = set(0, "order", tricky) && set(0, "my col", "b c");
    wait(300);
    const bool litInEdit = mainCommit && mainCommit->isEnabled();
    ok = ok && post();
    openFileMenu();
    const bool greyAfter = mainCommit && !mainCommit->isEnabled();
    step("Data tab: the main window's Commit is grey with nothing to commit, lit while a row is in edit, grey after the commit",
         greyBefore && litInEdit && greyAfter,
         !mainCommit ? QString("no action named Commit Connection")
         : QString("before: %1, in edit: %2, after: %3").arg(greyBefore ? "grey" : "lit", litInEdit ? "lit" : "grey", greyAfter ? "grey" : "lit"));
    step("edit types: columns named order and \"my col\"; a value with a quote and a backslash",
         ok && otherSession(one.arg(q("order"))) == tricky && otherSession(one.arg(q("my col"))) == "b c",
         QString("the database has: %1 | %2; %3").arg(otherSession(one.arg(q("order"))), otherSession(one.arg(q("my col"))), log()));

    // dates and a decimal as the grid shows them
    ok = set(0, "d", "2026-12-03") && set(0, "ts", "2026-12-03 10:11:12") && set(0, "amount", "12.5") && post();
    step(m_pg ? "edit types: a date, a timestamp and a numeric" : "edit types: a DATE, a DATETIME and a DECIMAL",
         ok && otherSession(one.arg("d")).startsWith("2026-12-03") && otherSession(one.arg("ts")).startsWith("2026-12-03 10:11:12")
         && otherSession(one.arg("amount")) == "12.50",
         QString("the database has: %1 | %2 | %3; %4").arg(otherSession(one.arg("d")), otherSession(one.arg("ts")), otherSession(one.arg("amount")), log()));

    if (!m_pg)
    {
        // BIT takes the number typed: MySQL stores a text given to it as the text's bytes
        ok = set(0, "b8", "7") && set(0, "b1", "1") && post();
        const QString bits = otherSession(one.arg("concat(cast(b8 as unsigned), '|', cast(b1 as unsigned))"));
        ok = ok && set(0, "b8", "255") && set(0, "b1", "0") && post();
        const QString again = otherSession(one.arg("concat(cast(b8 as unsigned), '|', cast(b1 as unsigned))"));
        step("edit types: a number typed into a BIT column is the number stored, in BIT(1) too",
             ok && bits == "7|1" && again == "255|0", QString("the database has: %1, then %2; %3").arg(bits, again, log()));
    }

    // a value that looks like a place to fill: "50%4" took the key's condition into itself
    ok = set(0, "my col", "50%4 of %1 %2 %3") && post();
    step("edit types: a value with %4 and %1 in it is stored as typed",
         ok && otherSession(one.arg(q("my col"))) == "50%4 of %1 %2 %3",
         QString("the database has: %1; %2").arg(otherSession(one.arg(q("my col"))), log()));

    // text beyond Latin-1: typed into a cell, and handed to a statement as a value
    {
        const QString words = QString::fromUtf8("\xC5\x81\xC3\xB3\x64\xC5\xBA \xE2\x82\xAC \xE8\xA1\xA8 \xF0\x9F\x98\x80");  // Lodz with its accents, the euro sign, a Han character, an emoji
        ok = set(0, "note", words) && post();
        QString bound;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, QString("select cast(:v<char[100]> as %1)").arg(m_pg ? "varchar(100)" : "char(100)"), toQueryParams() << words);
            bound = (QString) query.readValue();
        }
        catch (const QString &problem)
        {
            bound = "error: " + problem;
        }
        const QString stored = otherSession(one.arg("note"));
        const auto codes = [](const QString &text)
        {
            QStringList list;
            for (const QChar c : text)
                list << QString::number(c.unicode(), 16);
            return list.join(' ');
        };
        step("edit types: text beyond Latin-1 typed into a cell and given to a statement as a value arrives as it is",
             ok && stored == words && bound == words,
             QString("wanted %1; the cell stored %2; the bound value came back %3; %4").arg(codes(words), codes(stored), codes(bound), log()));
    }

    // PostgreSQL: a boolean and a jsonb, in a column named in mixed case
    if (m_pg)
    {
        ok = set(0, "Flag", "true") && set(0, "doc", "{\"b\": 2}") && post();
        step("edit types: a boolean in a column named \"Flag\", and a jsonb",
             ok && otherSession(one.arg(q("Flag"))) == "true" && otherSession(one.arg("doc")) == "{\"b\": 2}",
             QString("the database has: %1 | %2; %3").arg(otherSession(one.arg(q("Flag"))), otherSession(one.arg("doc")), log()));
    }

    // a value set to what it is: MySQL changes no row, and the post is no error
    ok = set(0, "note", "n") && post();
    step("edit types: a value set to what it was is posted, not \"not found\"", ok, log());

    // a new row with one cell typed: the key from AUTO_INCREMENT, the rest NULL
    grid->setCurrentIndex(grid->editModel()->index(0, column("order")));
    grid->addRecord();
    wait(300);
    int fresh = -1;
    for (int r = 0; r < grid->editModel()->rowCount(); ++r)
        if (grid->editModel()->index(r, column("id")).data(Qt::EditRole).toString().isEmpty())
            fresh = r;
    ok = fresh >= 0 && set(fresh, "order", "second") && post();
    step(m_pg ? "edit types: a new row with one cell typed gets its key from the identity column"
              : "edit types: a new row with one cell typed gets its key from AUTO_INCREMENT",
         ok && otherSession("select count(*) from " + table + " where " + q("order") + " = 'second' and id > 1 and d is null") == "1",
         QString("rows: %1; %2").arg(otherSession("select count(*) from " + table), log()));
    look("edit types");

    otherSession("drop table " + table);
    // the name filter named the table that is gone: it would hide every row
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->clear();
    browser->refresh();
    waitQuiet(15);
}

void toSmokeTest::exportSqlTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_export_test" : "TORA_EXPORT_TEST";
    const QString stepName = "Export as SQL: a row of every kind of column, with quotes, semicolons and line ends, comes back the same from the script";
    m_doing = "export " + table;
    // what the text column holds
    const QString nasty = QString::fromLatin1("it's; a \"test\"\nline two;\n\nlast & \\ %1 end");
    // 300 bytes, every value among them
    QByteArray bytes;
    for (int i = 0; i < 300; ++i)
        bytes.append(char((i * 7) % 256));
    const QString hex = QString::fromLatin1(bytes.toHex());

    QStringList setup;
    QString print, empty;
    if (m_oracle)
    {
        setup << "create table " + table + " (ID number primary key, TXT varchar2(200), D date, TS timestamp(6),"
                 " TSTZ timestamp(6) with time zone, IYM interval year to month, IDS interval day to second,"
                 " C clob, B blob, R raw(100), N number(10,2), \"my col\" varchar2(20))"
              << "insert into " + table + " (ID, TXT, D, TS, TSTZ, IYM, IDS, C, B, R, N, \"my col\") values (1,"
                 " 'it''s; a \"test\"' || chr(10) || 'line two;' || chr(10) || chr(10) || 'last & \\ %1 end',"
                 " to_date('2026-01-02 03:04:05', 'YYYY-MM-DD HH24:MI:SS'),"
                 " to_timestamp('2026-01-02 03:04:05.123456', 'YYYY-MM-DD HH24:MI:SS.FF6'),"
                 " to_timestamp_tz('2026-01-02 03:04:05.123456 +02:00', 'YYYY-MM-DD HH24:MI:SS.FF6 TZH:TZM'),"
                 " interval '1-2' year to month, interval '1 02:03:04.5' day to second,"
                 " to_clob(rpad('a', 998, 'a')) || to_clob('it''s;' || chr(10) || ';' || chr(10)) || to_clob(rpad('b', 3000, 'b'))"
                 " || to_clob(rpad('c', 3000, 'c')) || to_clob('''end'),"
                 " hextoraw('" + hex + "'), hextoraw('00FF27275C0A3B'), -12.5, 'x''y')"
              << "insert into " + table + " (ID) values (2)";
        print = "select TXT || '|' || to_char(D, 'YYYY-MM-DD HH24:MI:SS') || '|' || to_char(TS, 'YYYY-MM-DD HH24:MI:SS.FF6') || '|'"
                " || to_char(TSTZ, 'YYYY-MM-DD HH24:MI:SS.FF6 TZH:TZM') || '|' || to_char(IYM) || '|' || to_char(IDS) || '|'"
                " || dbms_lob.getlength(C) || '|' || dbms_lob.substr(C, 40, 990) || '|' || dbms_lob.substr(C, 10, 7005) || '|'"
                " || dbms_lob.getlength(B) || '|' || rawtohex(dbms_lob.substr(B, 300, 1)) || '|' || rawtohex(R) || '|' || to_char(N)"
                " || '|' || \"my col\" from " + table + " where ID = 1";
        empty = "select count(*) from " + table + " where ID = 2 and TXT is null and D is null and TS is null and TSTZ is null"
                " and IYM is null and IDS is null and C is null and B is null and R is null and N is null and \"my col\" is null";
    }
    else if (m_pg)
    {
        setup << "create table " + table + " (id int primary key, txt varchar(200), d date, ts timestamp, tstz timestamptz, iv interval,"
                 " c text, b bytea, n numeric(10,2), flag boolean, \"my col\" varchar(20))"
              << "insert into " + table + " (id, txt, d, ts, tstz, iv, c, b, n, flag, \"my col\") values (1,"
                 " E'it''s; a \"test\"\\nline two;\\n\\nlast & \\\\ %1 end', '2026-01-02', '2026-01-02 03:04:05.12',"
                 " '2026-01-02 03:04:05.12+02', '1 day 02:03:04.5',"
                 " repeat('a', 998) || E'it''s;\\n;\\n' || repeat('b', 6000) || '''end',"
                 " decode('" + hex + "', 'hex'), -12.50, true, 'x''y')"
              << "insert into " + table + " (id) values (2)";
        print = "select concat_ws('|', txt, d, ts, tstz at time zone 'UTC', iv, length(c), md5(c), encode(b, 'hex'), n, flag, \"my col\")"
                " from " + table + " where id = 1";
        empty = "select count(*) from " + table + " where id = 2 and txt is null and d is null and ts is null and tstz is null"
                " and iv is null and c is null and b is null and n is null and flag is null and \"my col\" is null";
    }
    else
    {
        setup << "create table " + table + " (id int primary key, txt varchar(200), d date, ts datetime(3), t time(3), c text, b blob,"
                 " r varbinary(100), n decimal(10,2), `my col` varchar(20))"
              << "insert into " + table + " (id, txt, d, ts, t, c, b, r, n, `my col`) values (1,"
                 " 'it''s; a \"test\"\\nline two;\\n\\nlast & \\\\ %1 end', '2026-01-02', '2026-01-02 03:04:05.120', '03:04:05.120',"
                 " concat(repeat('a', 998), 'it''s;\\n;\\n', repeat('b', 6000), '''end'),"
                 " unhex('" + hex + "'), X'00FF27275C0A3B', -12.50, 'x''y')"
              << "insert into " + table + " (id) values (2)";
        print = "select concat_ws('|', txt, d, ts, t, length(c), md5(c), hex(b), hex(r), n, `my col`) from " + table + " where id = 1";
        empty = "select count(*) from " + table + " where id = 2 and txt is null and d is null and ts is null and t is null"
                " and c is null and b is null and r is null and n is null and `my col` is null";
    }

    // each list of statements in one session, committed: a session given back to the pool rolls back
    const auto runAll = [&](const QStringList &statements)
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
        catch (const QString &problem)
        {
            return problem;
        }
        return QString();
    };
    const auto drop = [&]() { otherSession("drop table " + table); };

    drop();
    QString problem = runAll(setup);
    const QString before = otherSession(print);
    if (!problem.isEmpty() || !before.startsWith(nasty + "|") || otherSession(empty) != "1")
    {
        step(stepName, false, "the table could not be made: " + problem + " " + before.left(200));
        drop();
        return;
    }
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        drop();
        return;
    }
    for (int i = 0; i < 20 && grid->editModel()->rowCount() < 2; ++i)
        wait(250);

    // as the dialog of Export does it: the rows shown, every column, with the names
    toExportSettings settings(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::SQL,
                              false, true, QString(), QString());
    const QString script = grid->exportAsText(settings);

    // the same as CSV: the columns the grid shows, not the row's key it
    // keeps out of sight (ROWID, a copy of the primary key), which the
    // formats other than SQL all wrote out
    {
        toExportSettings csv(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                             false, true, ",", "\"");
        const QString heading = grid->exportAsText(csv).section('\n', 0, 0).trimmed();
        int shown = 0;
        for (int column = 1; column < grid->model()->columnCount(); ++column)
            shown += grid->isColumnHidden(column) ? 0 : 1;
        step("Export as CSV: the columns the grid shows, without its hidden row key", heading.count(',') + 1 == shown && shown > 0,
             QString("%1 columns shown, the heading: %2").arg(shown).arg(heading));
    }

    // the same as an Excel workbook, where this TOra writes one and an unzip is at hand to look in it
    if (toXlsxWriter::available())
    {
        const QString unzip = QStandardPaths::findExecutable("unzip");
        QTemporaryDir folder;
        const QString file = folder.path() + "/export.xlsx";
        toExportSettings book(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                              false, true, QString(), QString());
        QString notes;
        const QString problem = grid->exportWorkbook(file, book, &notes);
        int shown = 0;
        for (int column = 1; column < grid->model()->columnCount(); ++column)
            shown += grid->isColumnHidden(column) ? 0 : 1;
        if (unzip.isEmpty())
            step("Export as an Excel workbook: skipped", true, "no unzip here to look in the workbook");
        else
        {
            QProcess look;
            look.start(unzip, { "-p", file, "xl/worksheets/sheet1.xml" });
            look.waitForFinished(10000);
            const QString sheet = QString::fromUtf8(look.readAllStandardOutput());
            // the cells of the heading row: <c r="A1" ...>, <c r="B1" ...>
            static const QRegularExpression headingCell("<c r=\"[A-Z]+1\"");
            const int written = int(sheet.count(headingCell));
            step("Export as an Excel workbook: the columns the grid shows, without its hidden row key", problem.isEmpty() && written == shown && shown > 0,
                 problem.isEmpty() ? QString("%1 columns shown, %2 in the heading row").arg(shown).arg(written) : problem);
            step("Export as an Excel workbook: ordinary values written as they are, nothing said", problem.isEmpty() && notes.isEmpty(), notes);
            // "Include Row Numbers": the numbers, not an empty first column
            {
                toExportSettings numbered(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                          true, false, ",", "\"");
                const QString first = grid->exportAsText(numbered).section('\n', 0, 0).section(',', 0, 0).remove('"').trimmed();
                const QString numberedFile = folder.path() + "/numbered.xlsx";
                toExportSettings numberedBook(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                              true, false, QString(), QString());
                const QString refused = grid->exportWorkbook(numberedFile, numberedBook);
                QProcess numbers;
                numbers.start(unzip, { "-p", numberedFile, "xl/worksheets/sheet1.xml" });
                numbers.waitForFinished(10000);
                const QString numberedSheet = QString::fromUtf8(numbers.readAllStandardOutput());
                const bool inBook = numberedSheet.contains("<c r=\"A1\"><v>1</v>") || numberedSheet.contains("<c r=\"A1\" t=");
                step("Export with row numbers: the numbers are written, as CSV and as a workbook", first == "1" && refused.isEmpty() && inBook,
                     QString("CSV starts with [%1]; the workbook's A1 %2").arg(first, inBook ? "has a value" : "is empty"));
            }
            // Copy as text: the heading of the last column is underlined as wide as the column
            {
                toExportSettings text(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, 0, false, true, QString(), QString());
                const QStringList lines = grid->exportAsText(text).split('\n');
                const QString lastHeading = lines.value(0).trimmed().section(' ', -1);
                const QString lastLine = lines.value(1).trimmed().section(' ', -1);
                step("Copy as text: the last column's heading is underlined over its whole width",
                     lastHeading.size() > 1 && lastLine.size() >= lastHeading.size() && lastLine.count('=') == lastLine.size(),
                     QString("heading [%1], underline of %2").arg(lastHeading).arg(lastLine.size()));
            }
            // Save and Copy follow the window the keyboard is in, without the menus being opened
            {
                toFileMenu &file = toFileMenuSingle::Instance();
                toEditMenu &edit = toEditMenuSingle::Instance();
                file.saveAct->setEnabled(false);
                edit.copyAct->setEnabled(false);
                emit qApp->focusChanged(nullptr, grid);
                const bool lit = file.saveAct->isEnabled() && file.saveAsAct->isEnabled() && edit.copyAct->isEnabled() && edit.selectAllAct->isEnabled();
                QWidget plain;      // no editing window, nor inside one
                emit qApp->focusChanged(grid, &plain);
                const bool out = !file.saveAct->isEnabled() && !edit.copyAct->isEnabled();
                emit qApp->focusChanged(nullptr, grid);
                step("Save and Copy on the toolbar follow the window the keyboard is in", lit && out,
                     QString("with the keyboard in the grid: %1; in no editing window: %2").arg(lit ? "on" : "off", out ? "off" : "on"));
            }
            // Save As has its own button, right after Save on the main toolbar
            {
                toFileMenu &file = toFileMenuSingle::Instance();
                QToolBar *bar = m_window ? m_window->findChild<QToolBar*>("editToolbar") : nullptr;
                const QList<QAction*> acts = bar ? bar->actions() : QList<QAction*>();
                const int at = acts.indexOf(file.saveAct);
                const bool next = at >= 0 && at + 1 < acts.size() && acts.at(at + 1) == file.saveAsAct;
                const bool drawn = !file.saveAsAct->icon().isNull()
                                   && file.saveAsAct->icon().pixmap(24, 24).toImage() != file.saveAct->icon().pixmap(24, 24).toImage();
                step("Main toolbar: Save As has a button of its own after Save", next && drawn,
                     QString("after Save: %1; an icon of its own: %2").arg(next ? "yes" : "no", drawn ? "yes" : "no"));
            }
            // "Selected Only" takes the grid's selection, as the other formats do
            // (the selection never reached the workbook: headings and no row)
            {
                grid->clearSelection();
                grid->selectionModel()->select(grid->model()->index(0, 1), QItemSelectionModel::Select | QItemSelectionModel::Rows);
                const QString chosenFile = folder.path() + "/chosen.xlsx";
                toExportSettings chosen(toExportSettings::RowsSelected, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                        false, true, QString(), QString());
                const QString refused = grid->exportWorkbook(chosenFile, chosen);
                QProcess some;
                some.start(unzip, { "-p", chosenFile, "xl/worksheets/sheet1.xml" });
                some.waitForFinished(10000);
                const QString chosenSheet = QString::fromUtf8(some.readAllStandardOutput());
                const bool one = chosenSheet.contains("<row r=\"2\"") && !chosenSheet.contains("<row r=\"3\"");
                step("Export as an Excel workbook: only the selected rows when asked", refused.isEmpty() && one,
                     refused.isEmpty() ? QString("row 2 %1, row 3 %2").arg(chosenSheet.contains("<row r=\"2\"") ? "written" : "missing")
                                                                      .arg(chosenSheet.contains("<row r=\"3\"") ? "written" : "not written")
                                       : refused);
                grid->clearSelection();
            }
            // binary data as the grid shows it, hexadecimal; a LOB's own text,
            // not the description the memo editor puts before it
            const bool hexOk = sheet.contains(hex.left(32).toUpper());
            const bool lobOk = !sheet.contains("Datatype:") && sheet.contains(QString(40, 'a'));
            step("Export as an Excel workbook: binary data as hexadecimal, a LOB as its text", problem.isEmpty() && hexOk && lobOk,
                 QString("hexadecimal %1, LOB text %2").arg(hexOk ? "found" : "missing").arg(lobOk ? "as it is" : "not as it is"));
        }
    }

    // the table emptied, and filled by the script, cut as Run Script cuts one
    const toScriptSplit::Dialect dialect = m_oracle ? toScriptSplit::Oracle : m_pg ? toScriptSplit::Postgres : toScriptSplit::MySql;
    QStringList statements;
    statements << "delete from " + table;
    for (const toScriptSplit::Statement &statement : toScriptSplit::split(script, dialect))
        if (!statement.sqlplus)
            statements << statement.sql;
    problem = runAll(statements);
    const QString after = otherSession(print);
    const QString nulls = otherSession(empty);
    const QString rows = otherSession("select count(*) from " + table);
    const QString quoted = m_mysql ? "`my col`" : "\"my col\"";
    const bool ok = problem.isEmpty() && statements.size() == 3 && after == before && nulls == "1" && rows == "2"
                    && script.contains("." + table + " (ID, ", Qt::CaseInsensitive) && script.contains(quoted);
    step(stepName, ok,
         ok ? QString("%1 characters of script").arg(script.size())
            : QString("%1 statements; %2; rows %3, the empty row %4; before [%5] after [%6]; the script: %7")
              .arg(statements.size()).arg(problem.simplified().left(300), rows, nulls, before.left(150).simplified(),
                   after.left(150).simplified(), script.left(1500)));
    // SQL*Plus ends a statement at a blank line unless told not to: scripts
    // TOra writes for Oracle say so at their head (the text above has one)
    if (m_oracle)
    {
        QString ddl, why;
        try
        {
            toExtract extract(*m_connection, nullptr);
            extract.setHeading(true);
            extract.setPrompt(false);
            QList<QPair<QString, toCache::ObjectRef> > objects;
            const QString owner = m_connection->user().toUpper();
            objects.append(QPair<QString, toCache::ObjectRef>("TABLE", toCache::ObjectRef(owner, table.toUpper(), owner)));
            ddl = extract.create(objects);
        }
        catch (const QString &thrown)
        {
            why = thrown;
        }
        const auto first = [](const QString &text, const QString &set, const QString &statement)
        {
            const int at = text.indexOf(set);
            return at >= 0 && at < text.indexOf(statement, 0, Qt::CaseInsensitive);
        };
        const bool inExport = first(script, "SET SQLBLANKLINES ON", "INSERT INTO");
        const bool inDdl = first(ddl, "SET SQLBLANKLINES ON", "CREATE TABLE");
        step("Scripts written for Oracle say SET SQLBLANKLINES ON before their first statement: Export as SQL, and a generated DDL script",
             inExport && inDdl, QString("Export as SQL: %1; DDL: %2 %3").arg(inExport ? "yes" : "no", inDdl ? "yes" : "no",
                     inDdl ? QString() : why.isEmpty() ? ddl.left(400).simplified() : why.simplified().left(300)));
    }
    // Oracle: a BLOB of more than 2,000 bytes cannot be a literal. The
    // script would put NULL in its place: Export as SQL refuses and says
    // which value, rather than writing NULL for it
    if (m_oracle && grid && grid->editModel() && grid->editModel()->rowCount() >= 1)
    {
        QString updated;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery update(session, "update " + table + " set B = to_blob(utl_raw.copies(hextoraw('41'), 2001)) where ID = 1", toQueryParams());
            update.eof();
            session->commit();
        }
        catch (const QString &problem)
        {
            updated = problem;
        }
        const QString length = otherSession("select dbms_lob.getlength(B) from " + table + " where ID = 1");
        data->refreshWarn();
        waitQuiet(15);
        for (int i = 0; i < 40 && grid->editModel()->rowCount() < 2; ++i)
            wait(250);
        toExportSettings settings(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::SQL,
                                  false, true, QString(), QString());
        bool whole = true;
        QString why;
        const QString text = grid->exportAsText(settings, &whole, &why);
        step("Export as SQL: a BLOB too long for a literal is not written as NULL: nothing is written, and the value is named",
             !whole && text.isEmpty() && why.contains("2000") && why.contains("B"),
             QString("written: %1 characters; said: %2; update: %3, length %4; NULL in it: %5")
             .arg(text.size()).arg(why, updated.left(80), length, text.contains("NULL /*") ? "yes" : "no"));
    }
    // Oracle: the client is asked for UTF-8 proper. With Oracle's "UTF8" a
    // character outside the Basic Multilingual Plane arrived as replacement
    // characters and was stored as them, without a word.
    if (m_oracle)
    {
        QString read, sent, problem;
        const QString smile = QString::fromUtf8("x\xF0\x9F\x98\x80");
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, "select to_char(unistr('x\\D83D\\DE00')), dump('" + smile + "', 1016) from dual", toQueryParams());
            read = (QString)query.readValue();
            sent = (QString)query.readValue();
        }
        catch (const QString &said)
        {
            problem = said;
        }
        step("Oracle: a character outside the Basic Multilingual Plane (an emoji) is read whole and written whole",
             problem.isEmpty() && read == smile && sent.endsWith("78,f0,9f,98,80"),
             QString("read %1 as [%2]; what the server got: %3 %4").arg(read == smile ? "whole" : "damaged", QString::fromLatin1(read.toUtf8().toHex(' ')),
                                                                     sent.right(60), problem.left(120)));
    }
    // Oracle: a CLOB whose reading fails, at its first piece, at a later one
    // or by ending early, is not exported as the text read so far or as the
    // words of the failure. A value that itself holds such words is.
    if (m_oracle && grid && grid->editModel() && grid->editModel()->rowCount() >= 1)
    {
        QString updated;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery update(session, "declare\n  s varchar2(32000);\n  big clob;\nbegin\n"
                           "  for i in 1 .. 2000 loop s := s || unistr('\\00e9\\20ac\\d83d\\de00x'); end loop;\n"
                           "  for i in 1 .. 50 loop big := big || s; end loop;\n"
                           "  update " + table + " set B = hextoraw('41'), C = big where ID = 1;\n"
                           "  update " + table + " set C = '{could not be read: this is the value}' where ID = 2;\nend;", toQueryParams());
            update.eof();
            session->commit();
        }
        catch (const QString &problem)
        {
            updated = problem;
        }
        data->refreshWarn();
        waitQuiet(15);
        for (int i = 0; i < 40 && grid->editModel()->rowCount() < 2; ++i)
            wait(250);
        toExportSettings settings(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::SQL,
                                  false, true, QString(), QString());
        const auto exported = [&](const char *failing)
        {
            if (failing)
                toTestBarrier::failNext(failing);
            bool whole = true;
            QString why;
            const QString text = grid->exportAsText(settings, &whole, &why);
            return QString("%1/%2/%3/%4").arg(whole).arg(text.count('x') >= 100000 ? QString("all") : text.isEmpty() ? QString("none") : QString("part %1 of %2").arg(text.count('x')).arg(text.size()))
                   .arg(text.contains("{could not be read: this is the value}")).arg(why.simplified().left(110));
        };
        const QString good = exported(nullptr);
        const QString atFirst = exported("oracle.lobread.first");
        const QString atLater = exported("oracle.lobread.later");
        const QString early = exported("oracle.lobread.short");
        const QString again = exported(nullptr);
        step("Export as SQL: a CLOB whose reading fails or ends early is not written as what was read or as the failure's words; nothing is written, and the value is named",
             updated.isEmpty() && good.startsWith("1/all/1/") && again == good
             && atFirst.startsWith("0/none/0/") && atFirst.contains("could not be read") && atFirst.contains("C")
             && atLater.startsWith("0/none/0/") && atLater.contains("could not be read")
             && early.startsWith("0/none/0/") && early.contains("ended after"),
             QString("whole / the text / the value with the words / said. Read well: %1; first piece fails: %2; a later one: %3; ends early: %4; read again: %5; set up: %6")
             .arg(good, atFirst, atLater, early, again, updated.left(80)));
        // the text formats write the CLOB's text, not the words the grid shows for it
        QStringList texts;
        bool described = false;
        for (const int format : { int(toListViewFormatterIdentifier::CSV), int(toListViewFormatterIdentifier::TAB_DELIMITED),
                                  int(toListViewFormatterIdentifier::HTML), int(toListViewFormatterIdentifier::TEXT) })
        {
            settings = toExportSettings(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, format, false, true, ",", "\"");
            bool whole = true;
            QString why;
            const QString text = grid->exportAsText(settings, &whole, &why);
            described = described || text.contains("Datatype:");
            texts << QString("%1/%2").arg(whole).arg(text.count('x') >= 100000 ? QString("all") : QString("%1 x").arg(text.count('x')));
        }
        settings = toExportSettings(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV, false, true, ",", "\"");
        toTestBarrier::failNext("oracle.lobread.first");
        bool csvWhole = true;
        QString csvWhy;
        const QString csvFailed = grid->exportAsText(settings, &csvWhole, &csvWhy);
        step("Export as CSV, tab-delimited, HTML and text: a CLOB is written as its text, and one that cannot be read ends the export",
             !described && texts == QStringList({ "1/all", "1/all", "1/all", "1/all" }) && !csvWhole && csvFailed.isEmpty(),
             QString("the grid's description written: %1; whole/text per format: %2; a CLOB that fails: whole %3, %4 characters, said: %5")
             .arg(described).arg(texts.join(" ")).arg(csvWhole).arg(csvFailed.size()).arg(csvWhy.simplified().left(100)));
    }

    // leave the Data tab before its table goes
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->clear();
    drop();
    browser->refresh();
    waitQuiet(15);
}

namespace
{
    // A click as the window system delivers it
    void clickOn(QWidget *on, QPoint at)
    {
        static int stamp = 5000000;
        QWidget *top = on->window();
        if (QApplication::activeWindow() != top)
        {
            top->activateWindow();
            if (top->windowHandle())
                top->windowHandle()->requestActivate();
            QApplication::processEvents();
        }
        QWindow *native = top->windowHandle();
        if (!native)
            return;
        const QPoint local = on->mapTo(top, at);
        const QPoint global = on->mapToGlobal(at);
        stamp += 1000;
        qt_handleMouseEvent(native, local, global, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::NoModifier, stamp);
        QApplication::processEvents();
        stamp += 50;
        qt_handleMouseEvent(native, local, global, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier, stamp);
        QApplication::processEvents();
    }
}

// An error thrown while an event is handled ends at that event: TOra says it
// and goes on, whatever was thrown and wherever
void toSmokeTest::errorAtEventTest()
{
    m_doing = "errors at the event loop";
#if defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
    // Qt for Apple silicon carries no unwind tables: an exception cannot
    // pass its frames to the catch at the event loop, and the program ends
    // where it is thrown.
    step("An error thrown while an event is handled ends there: said in the status line, and TOra goes on", true,
         "not tested: on Apple silicon an exception cannot pass Qt's event dispatch, and TOra ends with it (a known issue)");
    return;
#endif
    const auto said = [&]()
    {
        QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    const auto tidy = [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
    };
    QStringList wrong, did;
    // one error: caught once, said in the status line, the window still there
    const auto thrown = [&](const QString &what, const QString &expected, int times, const std::function<void()> &start)
    {
        said();
        const int before = toApplication::caught();
        start();
        const bool came = waitUntil([&] { return toApplication::caught() >= before + times; }, 10);
        wait(400);
        const QString heard = said();
        tidy();
        const int caught = toApplication::caught() - before;
        if (!came || caught != times || !heard.contains(expected) || !m_window || !m_window->isVisible())
        {
            wrong << QString("%1: caught %2 (expected %3); the status line said \"%4\"").arg(what).arg(caught).arg(times).arg(heard.left(120));
            return false;
        }
        did << what;
        return true;
    };
    thrown("a text from a timer", "tora test: a text", 1, [] { QTimer::singleShot(0, qApp, [] { throw QString("tora test: a text"); }); });
    thrown("a connection's error from a queued call", "tora test: a connection's error", 1, []
    {
        QMetaObject::invokeMethod(qApp, [] { throw toConnection::exception("tora test: a connection's error", 3); }, Qt::QueuedConnection);
    });
    thrown("std::runtime_error", "tora test: a runtime error", 1, [] { QTimer::singleShot(0, qApp, [] { throw std::runtime_error("tora test: a runtime error"); }); });
    thrown("an int", "unknown kind", 1, [] { QTimer::singleShot(0, qApp, [] { throw 7; }); });

    // a button whose slot throws: clicked, it comes up again and takes the next click
    {
        QPushButton *button = new QPushButton("throws", m_window);
        button->setGeometry(8, 8, 90, 30);
        button->show();
        button->raise();
        int clicks = 0;
        connect(button, &QPushButton::clicked, button, [&clicks]
        {
            ++clicks;
            throw QString("tora test: a button, click %1").arg(clicks);
        });
        QApplication::processEvents();
        for (int click = 1; click <= 2; ++click)
            if (thrown(QString("a button's slot, click %1").arg(click), QString("tora test: a button, click %1").arg(click), 1, [&] { clickOn(button, button->rect().center()); })
                    && (button->isDown() || clicks != click))
                wrong << QString("the button after click %1: down %2, clicks counted %3").arg(click).arg(button->isDown()).arg(clicks);
        delete button;
    }

    // inside the loop of a dialog: the dialog stays, and closes as asked after
    // (the timers run inside the dialog's loop, as the error does)
    {
        const bool answersBefore = m_answersOwn;
        m_answersOwn = true;
        QDialog *dialog = new QDialog(m_window);
        dialog->setWindowTitle("tora test");
        bool returned = false, up = false, stays = false;
        int result = -1;
        const bool caught = thrown("inside a dialog's loop", "tora test: in a dialog", 1, [&]
        {
            QTimer::singleShot(0, dialog, [&] { result = dialog->exec(); returned = true; });
            QTimer::singleShot(300, dialog, [&] { up = dialog->isVisible(); throw QString("tora test: in a dialog"); });
            QTimer::singleShot(900, dialog, [&] { stays = dialog->isVisible() && !returned; dialog->accept(); });
        });
        const bool closed = waitUntil([&] { return returned; }, 10);
        if (caught && (!up || !stays || !closed || result != QDialog::Accepted))
            wrong << QString("the dialog: shown %1, still open after the error %2, closed when accepted %3 with result %4").arg(up).arg(stays).arg(closed).arg(result);
        delete dialog;
        m_answersOwn = answersBefore;
    }

    // an event of a worker thread: the thread goes on with its next event
    {
        QThread worker;
        QObject *there = new QObject;
        there->moveToThread(&worker);
        connect(&worker, &QThread::finished, there, &QObject::deleteLater);
        worker.start();
        thrown("an event of a worker thread", "tora test: in a worker", 1, [&]
        {
            QMetaObject::invokeMethod(there, [] { throw QString("tora test: in a worker"); }, Qt::QueuedConnection);
        });
        std::atomic<bool> next(false);
        QMetaObject::invokeMethod(there, [&next] { next = true; }, Qt::QueuedConnection);
        const bool goesOn = waitUntil([&] { return next.load(); }, 10);
        worker.quit();
        const bool ended = worker.wait(10000);
        if (!goesOn || !ended)
            wrong << QString("the worker thread after the error: took its next event %1, ended when asked %2").arg(goesOn).arg(ended);
    }

    // the same error many times at once: each is caught
    thrown("the same error forty times at once", "tora test: again and again", 40, []
    {
        for (int i = 0; i < 40; ++i)
            QTimer::singleShot(0, qApp, [] { throw QString("tora test: again and again"); });
    });

    step("An error thrown while an event is handled ends there: said in the status line, and TOra goes on",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
}

// The server has closed the sessions of the pool, and the user goes on in the
// Data tab: another table, Refresh, the single record view
void toSmokeTest::lostSessionTest(toBrowser *browser)
{
    const QString a = m_pg ? "tora_lost_a" : "TORA_LOST_A", b = m_pg ? "tora_lost_b" : "TORA_LOST_B";
    m_doing = "lost session " + a;
    for (const QString &table : { a, b })
    {
        otherSession("drop table if exists " + table);
        otherSession("create table " + table + " (id int primary key, note varchar(20))");
        otherSession("insert into " + table + " values (1, '" + table.toLower() + " one'), (2, '" + table.toLower() + " two')");
    }
    const auto said = [&]()
    {
        QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    const auto tidy = [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
    };
    // Every idle session of the pool, two at the least, is ended on the
    // server: the last one lent ends the others, which are back in the pool
    // by then, and then itself.
    const auto lose = [&]() -> int
    {
        const QString mine = m_pg ? "select pg_backend_pid()" : "select connection_id()";
        QStringList ids;
        QList<QSharedPointer<toConnectionSubLoan>> held;
        const int idle = qMax(2, m_connection->sessionsLeft() - m_connection->sessionsOut());
        for (int tries = 0; held.size() < idle && tries < idle + 12; ++tries)
            try
            {
                QSharedPointer<toConnectionSubLoan> loan(new toConnectionSubLoan(*m_connection));
                toQuery query(*loan, mine, toQueryParams());
                const QString id = (QString) query.readValue();
                while (!query.eof())
                    query.readValue();
                ids << id;
                held << loan;
            }
            catch (const QString &)
            {
                // (one the server had closed already: TOra drops it)
            }
        if (held.size() < 2)
            return 0;
        QSharedPointer<toConnectionSubLoan> last = held.takeLast();
        held.clear();
        wait(300);
        int ended = 0;
        for (const QString &id : std::as_const(ids))
            try
            {
                toQuery kill(*last, m_pg ? QString("select pg_terminate_backend(%1)").arg(id.toLongLong()) : QString("kill %1").arg(id.toLongLong()), toQueryParams());
                kill.eof();
                ++ended;
            }
            catch (const QString &)
            {
                // its own end is an error to the session that asked for it
                ended += id == ids.last() ? 1 : 0;
            }
        last.clear();
        wait(500);
        tidy();
        said();
        return ended;
    };
    // the table's row in the browser's list, clicked
    const auto choose = [&](const QString &table)
    {
        for (QTableView *view : browser->findChildren<QTableView*>())
            if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view))
                for (int row = 0; row < view->model()->rowCount(); ++row)
                    if (!view->isRowHidden(row) && view->model()->index(row, 1).data().toString() == table)
                    {
                        view->scrollTo(view->model()->index(row, 1));
                        QApplication::processEvents();
                        clickOn(view->viewport(), view->visualRect(view->model()->index(row, 1)).center());
                        return true;
                    }
        return false;
    };
    browser->refresh();
    waitQuiet(15);
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->clear();
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    QStringList wrong, did;
    if (!openData(browser, a, data, grid))
        wrong << "the Data tab did not open";
    else
    {
        if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
            filter->setText(m_pg ? "tora_lost_" : "TORA_LOST_");
        wait(400);
        waitQuiet(15);
        RecordForm form(data, grid);
        const auto rows = [&]() { return grid->editModel() ? grid->editModel()->rowCount() : 0; };
        const auto first = [&]() { return rows() > 0 && form.column("note") >= 0 ? grid->editModel()->index(0, form.column("note")).data(Qt::EditRole).toString() : QString(); };
        // What the user did met a session the server had closed: TOra is
        // there, says so, shows no rows it could not read; and doing it
        // again, a few times at the most, shows the rows from a new session.
        const auto check = [&](const QString &what, int ended, const QString &expected, const std::function<void()> &act, const std::function<void()> &again)
        {
            const int caughtBefore = toApplication::caught();
            act();
            QString heard;
            waitUntil([&] { heard = m_window->statusBar()->currentMessage().simplified(); return heard.contains("closed this session"); }, 15);
            wait(500);
            waitQuiet(15);
            said();
            tidy();
            const bool alive = m_window && m_window->isVisible() && data->isVisible();
            const int shown = rows();
            // the Data tab did not deal with it: what it was doing was cut off
            // in the middle, and the tries below would each wait their time out
            if (toApplication::caught() != caughtBefore)
            {
                wrong << QString("%1: %2 sessions ended; the error left the Data tab and ended at the event loop (%3 times); the status line said \"%4\"")
                         .arg(what).arg(ended).arg(toApplication::caught() - caughtBefore).arg(heard.left(90));
                return;
            }
            int tries = 0;
            for (; tries < 8 && first() != expected; ++tries)
            {
                again();
                waitUntil([&] { return first() == expected; }, 6);
                waitQuiet(15);
            }
            said();
            tidy();
            if (ended < 2 || !alive || !heard.contains("closed this session") || shown != 0 || first() != expected || toApplication::caught() != caughtBefore)
                wrong << QString("%1: %2 sessions ended; TOra there: %3; the status line said \"%4\"; rows shown then: %5; after %6 more tries the first row is \"%7\" (expected \"%8\"); "
                                 "errors that reached the event loop: %9")
                         .arg(what).arg(ended).arg(alive).arg(heard.left(90)).arg(shown).arg(tries).arg(first(), expected).arg(toApplication::caught() - caughtBefore);
            else
                did << QString("%1: said, no rows, the rows after %2 more").arg(what).arg(tries);
        };
        QAction *refresh = form.act("Refresh data");
        const auto press = [&](QAction *action)
        {
            for (QToolButton *button : data->findChildren<QToolButton*>())
                if (button->defaultAction() == action && button->isVisible())
                {
                    clickOn(button, button->rect().center());
                    return;
                }
            // (the bar is too narrow for the button: from an event, as the click is)
            QMetaObject::invokeMethod(action, &QAction::trigger, Qt::QueuedConnection);
            wait(100);
        };
        // another table is clicked in the list
        int ended = lose();
        check("another table chosen", ended, b.toLower() + " one", [&] { choose(b); }, [&] { choose(a); wait(300); waitQuiet(10); choose(b); });
        // Refresh on the Data tab
        ended = lose();
        if (!refresh)
            wrong << "the Data tab has no Refresh";
        else
            check("Refresh", ended, b.toLower() + " one", [&] { press(refresh); }, [&] { press(refresh); });
        // A change is typed and posted. The Post says it in the same words,
        // with no question of TOra's own in them, and goes through on a
        // later try, from a new session.
        if (refresh && rows() > 0 && form.column("note") >= 0)
        {
            ended = lose();
            const int caughtBefore = toApplication::caught();
            const auto heard = [&]()
            {
                QString text = said();
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                            text += " " + message->Message->text().simplified();
                tidy();
                return text;
            };
            QStringList lines;
            bool posted = false;
            for (int tries = 0; tries < 8 && !posted; ++tries)
            {
                if (!grid->editModel()->changed())
                    grid->editModel()->setData(grid->editModel()->index(0, form.column("note")), "typed", Qt::EditRole);
                data->save();
                wait(800);
                waitQuiet(15);
                lines << heard();
                posted = !grid->editModel()->changed() && data->hasUncommitted();
            }
            if (data->hasUncommitted())
            {
                data->rollbackPosted();
                waitUntil([&] { return !data->hasUncommitted(); }, 15);
            }
            if (grid->editModel() && grid->editModel()->changed())
                data->cancelEdit();
            waitQuiet(15);
            const QString all = lines.join(" / ");
            if (ended < 2 || !lines.value(0).contains("closed this session") || all.contains("SHOW VARIABLES") || !posted
                    || toApplication::caught() != caughtBefore)
                wrong << QString("a Post: %1 sessions ended; said [%2]; posted in the end: %3; errors that reached the event loop: %4")
                         .arg(ended).arg(all.left(300)).arg(posted).arg(toApplication::caught() - caughtBefore);
            else
                did << QString("a Post: said, posted after %1 more").arg(lines.size() - 1);
            press(refresh);
            waitUntil([&] { return first() == b.toLower() + " one"; }, 10);
            waitQuiet(15);
        }
        // with the single record view open on the row
        if (form.single && rows() > 0)
        {
            grid->setCurrentIndex(grid->editModel()->index(0, form.column("note")));
            form.single->setChecked(true);
            wait(300);
            ended = lose();
            check("another table chosen with the single record view open", ended, a.toLower() + " one", [&] { choose(a); },
                  [&] { choose(b); wait(300); waitQuiet(10); choose(a); });
            form.single->setChecked(false);
        }
        // Auto Refresh off: the table is chosen, and Refresh reads it
        // (the boxes of the single record view come and go with the rows)
        QCheckBox *automatic = nullptr;
        for (QCheckBox *box : data->findChildren<QCheckBox*>())
            if (box->text().remove('&') == "Auto Refresh")
                automatic = box;
        if (automatic && automatic->isChecked() && refresh)
        {
            automatic->setChecked(false);
            choose(b);
            wait(400);
            waitQuiet(10);
            ended = lose();
            check("Refresh with Auto Refresh off", ended, b.toLower() + " one", [&] { press(refresh); }, [&] { press(refresh); });
            automatic->setChecked(true);
        }
    }
    // the pool holds no session the server closed when the next step starts
    for (int i = 0; i < 12 && otherSession("select 1") != "1"; ++i)
        wait(100);
    tidy();
    said();
    step("Data tab, the server has closed the sessions: another table, Refresh and the single record view say so, show no rows, and read them from a new session on the next try",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    for (const QString &table : { a, b })
        otherSession("drop table if exists " + table);
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->clear();
    browser->refresh();
    waitQuiet(15);
}

// MySQL and MariaDB: BIT and YEAR read a text as something else than it
// shows (a text is a BIT's bytes, and the text '0' is the year 2000). What
// is typed into a BIT cell is the number stored, a year is the server's for
// its digits but for 0, the grid's word for 0000, a text that is no number
// is refused, and a row is found by such a key. Judged by what another
// session finds in the table.
void toSmokeTest::typedValuesTest(toBrowser *browser)
{
    if (!m_mysql)
        return;
    const QString table = "TORA_TYPED", keyed = "TORA_TYPED_KEY";
    m_doing = "typed values " + table;
    const auto said = [&]()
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
    otherSession("drop table if exists " + table);
    otherSession("drop table if exists " + keyed);
    const auto always = qScopeGuard([=, this]() { otherSession("drop table if exists " + table); otherSession("drop table if exists " + keyed); });
    const QString made = otherSession("create table " + table + " (ID int primary key, B8 bit(8), B64 bit(64), Y year, NAME varchar(10))");
    otherChange("insert into " + table + " values (1, 1, 1, 2001, 'one'), (2, 2, 2, 0, 'two')");
    const QString holds = "select group_concat(concat(ID, '=', B8 + 0, '/', B64 + 0, '/', Y + 0, '/', NAME) order by ID separator ' ') from " + table;
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    browser->refresh();
    waitQuiet(15);
    if (made.startsWith("error") || !openData(browser, table, data, grid))
    {
        step("Data tab, MySQL and MariaDB: the test's table of BIT and YEAR columns opens", false, made.left(200));
        return;
    }
    RecordForm form(data, grid);
    QStringList wrong, did;
    const auto type = [&](const QString &name, const QString &heading, const QString &text)
    {
        const int row = form.rowOf("NAME", name);
        if (row < 0)
            return false;
        grid->setCurrentIndex(grid->editModel()->index(row, form.column(heading)));
        return grid->editModel()->setData(grid->editModel()->index(row, form.column(heading)), text, Qt::EditRole);
    };
    // typed into row "one", posted and committed: the table holds this
    const auto taken = [&](const QString &heading, const QString &text, const QString &expected)
    {
        said();
        const bool typed = type("one", heading, text);
        recordFormStore(data, grid);
        const QString got = otherSession(holds), heard = said();
        if (!typed || got != expected)
            wrong << QString("%1 in %2: typed %3, holds [%4], not [%5]; said: %6").arg(text, heading).arg(typed).arg(got, expected, heard.left(120));
        else
            did << text + " in " + heading;
    };
    // typed, and the Post refused: the table holds what it held
    const auto refused = [&](const QString &heading, const QString &text)
    {
        said();
        const QString before = otherSession(holds);
        const bool typed = type("one", heading, text);
        data->save();
        wait(1500);
        waitQuiet(15);
        const QString heard = said();
        data->cancelEdit();
        wait(400);
        if (data->hasUncommitted())
            data->rollbackPosted();
        waitQuiet(15);
        const QString got = otherSession(holds);
        if (!typed || got != before || !heard.contains("ERROR"))
            wrong << QString("%1 in %2: typed %3, holds [%4], held [%5]; said: %6").arg(text, heading).arg(typed).arg(got, before, heard.left(120));
        else
            did << text + " in " + heading + " refused";
    };
    taken("B64", "5", "1=1/5/2001/one 2=2/2/0/two");
    taken("B64", "+7", "1=1/7/2001/one 2=2/2/0/two");
    taken("B64", "18446744073709551615", "1=1/18446744073709551615/2001/one 2=2/2/0/two");
    taken("B8", "255", "1=255/18446744073709551615/2001/one 2=2/2/0/two");
    taken("B64", "9", "1=255/9/2001/one 2=2/2/0/two");
    for (const char *text : { "0x05", "true", "5.00", "b'10101'", "18446744073709551616" })
        refused("B64", text);
    refused("B8", "300");
    step("Data tab, MySQL and MariaDB: a number typed into a BIT column is the number stored, and a text that is no whole number is refused; none is stored "
         "as its bytes", wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    wrong.clear();
    did.clear();

    taken("Y", "0", "1=255/9/0/one 2=2/2/0/two");
    taken("Y", "2026", "1=255/9/2026/one 2=2/2/0/two");
    taken("Y", "00", "1=255/9/2000/one 2=2/2/0/two");
    taken("Y", "0000", "1=255/9/0/one 2=2/2/0/two");
    taken("Y", "01", "1=255/9/2001/one 2=2/2/0/two");
    taken("Y", "99", "1=255/9/1999/one 2=2/2/0/two");
    refused("Y", "abc");
    refused("Y", "3000");
    {
        // a copy of the row with the year 0 holds the year 0
        said();
        const int source = form.rowOf("NAME", "two");
        grid->setCurrentIndex(grid->editModel()->index(source, form.column("ID")));
        grid->duplicateRecord();
        wait(500);
        const int copy = grid->currentIndex().row();
        const bool typed = copy != source && grid->editModel()->setData(grid->editModel()->index(copy, form.column("ID")), "3", Qt::EditRole);
        recordFormStore(data, grid);
        const QString got = otherSession(holds), expected = "1=255/9/1999/one 2=2/2/0/two 3=2/2/0/two";
        if (!typed || got != expected)
            wrong << QString("the copy of the row with the year 0: typed %1, holds [%2], not [%3]; said: %4").arg(typed).arg(got, expected, said().left(120));
        else
            did << "the copy of the row with the year 0";
    }
    step("Data tab, MySQL and MariaDB: 0 typed into a YEAR column is the year 0000 the grid shows as 0, also in a copied row; 00 is 2000 and 99 is 1999 as on the server, "
         "other years as typed, and no year refused",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    wrong.clear();
    did.clear();

    // rows found by such a key: the year 0 beside 2000, and the number 5 beside 53, the code of the character 5
    for (const QString &kind : { QString("year"), QString("bit(8)") })
    {
        const bool year = kind == "year";
        otherSession("drop table if exists " + keyed);
        const QString madeKeyed = otherSession("create table " + keyed + " (K " + kind + " primary key, NAME varchar(10))");
        otherChange("insert into " + keyed + " values (" + (year ? "0, 'zero'), (2000, 'other')" : "5, 'five'), (53, 'other')"));
        const QString keyHolds = "select group_concat(concat(K + 0, '=', NAME) order by K separator ' ') from " + keyed;
        browser->refresh();
        waitQuiet(15);
        if (madeKeyed.startsWith("error") || !openData(browser, keyed, data, grid))
        {
            wrong << kind + ": the table or its Data tab: " + madeKeyed.left(120);
            continue;
        }
        RecordForm other(data, grid);
        const QString first = year ? "zero" : "five";
        said();
        int row = other.rowOf("NAME", first);
        grid->setCurrentIndex(grid->editModel()->index(row, other.column("NAME")));
        const bool typed = row >= 0 && grid->editModel()->setData(grid->editModel()->index(row, other.column("NAME")), "changed", Qt::EditRole);
        recordFormStore(data, grid);
        const QString changed = otherSession(keyHolds), heard = said();
        row = other.rowOf("NAME", "changed");
        if (row >= 0)
        {
            grid->setCurrentIndex(grid->editModel()->index(row, other.column("NAME")));
            grid->deleteRecord();
            recordFormStore(data, grid);
        }
        const QString after = otherSession(keyHolds);
        const QString wantChanged = year ? "0=changed 2000=other" : "5=changed 53=other", wantAfter = year ? "2000=other" : "53=other";
        if (!typed || changed != wantChanged || after != wantAfter)
            wrong << QString("a %1 key: typed %2, after the change [%3], after the delete [%4]; said: %5 %6").arg(kind).arg(typed).arg(changed, after, heard.left(100), said().left(100));
        else
            did << "a " + kind + " key";
    }
    step("Data tab, MySQL and MariaDB: a row is changed and deleted by a YEAR key of 0 and by a BIT key, and the row beside it is left alone",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
}
