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
#include "core/toquestion.h"
#include "core/toglobalevent.h"
#include "tools/toresultextent.h"
#include "tools/toextentview.h"
#include "editor/tomodeleditor.h"
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonDocument>
#include "assistant/toassistanttools.h"
#include "assistant/toassistantsession.h"
#include "main/tosmoketestparts.h"
#include "main/toapplication.h"
#include "connection/toqmysqltraits.h"
#include "main/tomessage.h"
#include <QtCore/QThread>
#include <QtWidgets/QDialog>
#include <QtWidgets/QToolButton>
#include <atomic>
#include <stdexcept>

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
            expect("a long text", set(rowOf("ID", "1"), "DOC", "x\r\ny") && post(), "1", "a<CR><LF>1/x<CR><LF>y/x<CR><LF>y/m");
            expect("the key", set(rowOf("ID", "1"), "CODE", "c\r\n1") && post(), "1", "c<CR><LF>1/x<CR><LF>y/x<CR><LF>y/m");
            shows(lines, 3);
            expect("a cell under the new key", set(rowOf("ID", "1"), "NOTE", "o") && post(), "1", "c<CR><LF>1/x<CR><LF>y/x<CR><LF>y/o");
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
        // the key's column is named as the database writes it (id on PostgreSQL)
        const auto keyId = [](const QJsonObject &answer)
        {
            const QJsonObject key = answer.value("key_of_the_row").toObject();
            return key.value(key.contains("ID") ? "ID" : "id").toString();
        };
        const QJsonObject changed = call(QJsonObject { { "row", rowOf("ID", "2") + 1 }, { "values", QJsonObject { { "name", "by the tool" } } } });
        const bool waits = data->hasUncommitted();
        const QString outside = print(table, "id", "name");
        // a key that is taken: the database refuses, and nothing is left waiting in the grid
        ready();
        const QJsonObject refused = call(QJsonObject { { "row", rowOf("ID", "2") + 1 }, { "values", QJsonObject { { "ID", "1" } } } });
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
        grid->revertChanges();
        wait(300);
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
            grid->revertChanges();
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
            grid->revertChanges();
            wait(300);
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
        if (!m_oracle)     // (on Oracle every column of a new row is written)
        {
            const QString withDefault = m_pg ? "tora_key_default" : "TORA_KEY_DEFAULT";
            runAll({ dropOf(withDefault) });
            const QString made = runAll({ "create table " + withDefault + " (id integer primary key, name varchar(20) default 'dflt', qty integer default 3, "
                                          "twice integer generated always as (id * 2) stored)",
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
                const QJsonObject exact = call(QJsonObject { { "row", 1 }, { "values", QJsonObject { { "Name", "to Mixed" } } } });
                commit();
                waitUntil([&] { return grid->editModel() && grid->editModel()->columnCount() > 1 && grid->editModel()->rowCount() == 1; }, 10);
                const QJsonObject unclear = call(QJsonObject { { "row", 1 }, { "values", QJsonObject { { "NAME", "which" } } } });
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
                besideHeld = QString("first: %1; the row beside it posted: %2; again: %3")
                             .arg(first.value("error").toString().contains("Another session holds this row") ? QString("held") : first.value("error").toString().right(120))
                             .arg(other.value("posted").toBool())
                             .arg(second.value("error").toString().contains("Another session holds this row") ? QString("held") : second.value("error").toString().right(160));
            }
            catch (const QString &said)
            {
                besideHeld = "error: " + said;
            }
            if (grid->editModel())
                grid->revertChanges();
            data->rollbackPosted();
            wait(600);
            step("Data tab: a held row is still said to be held after the tab posted the row beside it",
                 besideHeld == "first: held; the row beside it posted: 1; again: held", besideHeld);
            shows(table, 2);
            ready();
        }
        // Both calls stay outstanding through the deadline. A different
        // window can take input, while this grid refuses a close or repost.
        {
            toConnectionSubLoan holder(*m_connection);
            toQuery lock(holder, QString("select id from %1 where id = 2 for update").arg(table), toQueryParams());
            while (!lock.eof())
                lock.readValue();
            toTestBarrier::arm("post.cancel");
            toTestBarrier::arm("post.discarded");
            auto release = qScopeGuard([]
            {
                toTestBarrier::open("post.cancel");
                toTestBarrier::open("post.discarded");
            });
            QLineEdit other;
            QTimer input;
            bool guarded = false;
            connect(&input, &QTimer::timeout, &other, [&]
            {
                if (!data->isEnabled() && other.text().isEmpty())
                {
                    guarded = !data->mayClose() && !data->maybeSave();
                    QCoreApplication::postEvent(&other, new QKeyEvent(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, "x"));
                }
            });
            input.start(100);
            QElapsedTimer elapsed;
            elapsed.start();
            const auto answer = call(QJsonObject { { "key", QJsonObject { { "ID", "2" } } }, { "values", QJsonObject { { "NAME", "abandoned" } } } });
            input.stop();
            const auto ms = elapsed.elapsed();
            const bool detached = toTestBarrier::reached("post.cancel") && !toTestBarrier::reached("post.discarded")
                                  && !data->hasUncommitted() && data->isEnabled();
            toTestBarrier::open("post.cancel");
            holder->rollback();
            const bool discarded = waitUntil([] { return toTestBarrier::reached("post.discarded"); }, 10);
            toTestBarrier::open("post.discarded");
            const bool clean = !print(table, "id", "name").contains("abandoned");
            step("Data tab: input continues through a stuck cancel, and its session is discarded after both calls finish",
                 guarded && other.text() == "x" && detached && ms < 15000 && discarded && clean
                 && answer.value("error").toString().contains("isolated for rollback"),
                 QString("input %1, guarded %2, detached %3 after %4 ms, discarded %5, clean %6: %7")
                 .arg(other.text()).arg(guarded).arg(detached).arg(ms).arg(discarded).arg(clean).arg(answer.value("error").toString().right(240)));
            ready();
        }
        delete session.data();
        step("Data tab: a row that another session holds is not posted and is said so, without the window waiting for that session",
             heldRow.contains("Another session holds this row") && heldRow.contains("in under 15 s: 1; other sessions see held: 0")
             && heldRow.contains("(alive)") && heldRow.contains("work left open in the tab: 0"), heldRow);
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
             m_oracle || defaults.startsWith("1=one,5=<null>,6=dflt (posted 1, 1)"), defaults);
        step("Data tab: an editor opened on a NULL cell and closed with nothing typed writes nothing, in a row read and in a new one",
             m_oracle || (passed.startsWith("changes waiting on the row read: 0; new row posted: 1; ")
                          && passed.contains("5=<null>/<null>") && passed.contains("7=dflt/3")), passed);
        step("Data tab: a duplicated row holds the NULLs of its source, and a computed column is left to the database",
             m_oracle || (copied.startsWith("posted: 1; ") && copied.contains("8=<null>/<null>") && copied.endsWith("twice of 8: 16")), copied);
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
            const int before = grid->editModel()->rowCount();
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "2"), column("ID")));
            grid->duplicateRecord();
            wait(500);
            const QString refused = said();
            step("Data tab: a row whose BLOB is larger than a new row can be given is not duplicated, and TOra says so",
                 grid->editModel()->rowCount() == before && !grid->editModel()->changed() && refused.contains("not duplicated"),
                 QString("rows %1 then %2, something waits: %3, said: %4").arg(before).arg(grid->editModel()->rowCount())
                 .arg(grid->editModel()->changed()).arg(refused.left(160)));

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
    tidy();
}

bool toSmokeTest::openData(toBrowser *browser, const QString &table, toResultTableData *&data, toResultTableViewEdit *&grid)
{
    // the table in the list: on the page of tables (a step before may have
    // left the browser on another kind), narrowed by the field, then chosen
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    toAssistantGui::setControl(browser, "browserObjectType", "Tables");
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
    const QModelIndex cell = grid->editModel()->index(0, column("note"));
    const auto text = [&]() { return cell.data(Qt::EditRole).toString(); };
    const bool read = text().size() == length;

    // in its cell: one character changed, as the keys do it
    {
        QStyleOptionViewItem option;
        QAbstractItemDelegate *delegate = grid->itemDelegateForIndex(cell);
        QWidget *editor = delegate->createEditor(grid->viewport(), option, cell);
        delegate->setEditorData(editor, cell);
        if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
            for (int key : { Qt::Key_Home, Qt::Key_Delete, Qt::Key_Z })
            {
                QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, key == Qt::Key_Z ? QString("z") : QString());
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
    grid->revertChanges();
    wait(300);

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
        QKeyEvent press(QEvent::KeyPress, Qt::Key_F2, Qt::NoModifier);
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
        grid->revertChanges();
        wait(300);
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
        QLineEdit *other = data->findChild<QLineEdit*>(QString::number(column("other")));
        QLineEdit *note = data->findChild<QLineEdit*>(QString::number(column("note")));
        const qsizetype inForm = note ? note->text().size() : -1;
        if (other)
        {
            other->setFocus();
            other->selectAll();
            for (const QChar c : QString("new"))
            {
                QKeyEvent press(QEvent::KeyPress, Qt::Key_A + (c.toUpper().unicode() - 'A'), Qt::NoModifier, QString(c));
                QApplication::sendEvent(other, &press);
            }
            emit other->editingFinished();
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
             single && other && inForm == length && waiting == 1 && after == length && stored == QString("%1/new/E").arg(length),
             QString("the form's field held %1 characters; changes waiting %2; the text then %3; the table holds [%4]")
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
    // The single record view shows a row and changes none. The steps and the
    // parts of steps that type into it wait for the view that edits again.
    const bool FormEdits = !toResultDataSingle::ViewOnly;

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
        // the form's field of a column, and its NULL box
        QLineEdit *field(const QString &heading) const { return data->findChild<QLineEdit*>(QString::number(column(heading))); }
        QCheckBox *null(const QString &heading) const
        {
            QLineEdit *edit = field(heading);
            if (!edit)
                return nullptr;
            const QList<QLineEdit*> edits = edit->parentWidget()->findChildren<QLineEdit*>(QString(), Qt::FindDirectChildrenOnly);
            const QList<QCheckBox*> boxes = edit->parentWidget()->findChildren<QCheckBox*>(QString(), Qt::FindDirectChildrenOnly);
            return boxes.value(edits.indexOf(edit));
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
        void click(QWidget *on, QPoint at) const
        {
            static int stamp = 0;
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
        void key(int code, const QString &text = QString()) const
        {
            awake();
            QWindow *native = window()->windowHandle();
            if (!native)
                return;
            qt_handleKeyEvent(native, QEvent::KeyPress, code, Qt::NoModifier, text, false, 1);
            qt_handleKeyEvent(native, QEvent::KeyRelease, code, Qt::NoModifier, text, false, 1);
            QApplication::processEvents();
        }
        // letters, after what the field holds
        void keys(const QString &text) const
        {
            key(Qt::Key_End);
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
        void type(QLineEdit *edit, const QString &text) const
        {
            edit->setFocus();
            edit->selectAll();
            for (const QChar c : text)
            {
                QKeyEvent press(QEvent::KeyPress, Qt::Key_A + (c.toUpper().unicode() - 'A'), Qt::NoModifier, QString(c));
                QApplication::sendEvent(edit, &press);
            }
            emit edit->editingFinished();
        }
    };
}

// The steps of the single record view alone, in a Schema Browser of their own
void toSmokeTest::recordFormAlone()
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
    // (Oracle: the steps below are written in the SQL of the other two)
    if (!FormEdits)
        step("Data tab, single record view: its steps that type into it: skipped", true,
             "the view shows a row and changes none; held back are the NULL box, NULL unticked again, "
             "the mouse and the keys, and two fields typed one after the other");
    recordFormViewOnlyTest(browser);
    if (m_oracle)
    {
        if (FormEdits)
            recordFormClicksTest(browser);
        errorAtEventTest();
        return;
    }
    recordFormRowsTest(browser);
    if (FormEdits)
        recordFormNullTest(browser);
    recordFormRefreshTest(browser);
    binaryNotTextTest(browser);
    editPasteTest(browser);
    memoNullTest(browser);
    if (FormEdits)
    {
        recordFormUntickTest(browser);
        recordFormClicksTest(browser);
        recordFormTwoFieldsTest(browser);
    }
    keyTimeTest(browser);
    keyTypesTest(browser);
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
        QLineEdit *edit = form.field("a");
        const QJsonObject told = call("set_control", { { "id", edit ? edit->objectName() : QString("?") }, { "value", "changed" } });
        wait(300);
        const QString said = QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(300);
        edit = form.field("a");
        const QString field = edit ? edit->text() : QString("?"), row = form.value(form.rowOf("id", "1"), "a").toString();
        const bool waits = grid->editModel() && grid->editModel()->changed();
        // (a field that only shows is no control at all: any refusal will do then)
        const QString refusal = told.value("error").toString();
        kept = (FormEdits ? refusal.contains("single record view") : !refusal.isEmpty()) && field == "abc" && row == "abc" && !waits;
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

void toSmokeTest::recordFormRowsTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_rows" : "TORA_FORM_ROWS";
    m_doing = "record form " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (name varchar(20), city varchar(20), c varchar(20), id int primary key)");
    otherSession("insert into " + table + " values ('Ann', 'Oslo', null, 1), ('Bob', 'Rome', 'c2', 2)");
    const QString held = m_pg ? "select string_agg(name || '/' || city || '/' || coalesce(c, 'NULL'), ' ' order by id) from " + table
                         : "select group_concat(concat(name, '/', city, '/', coalesce(c, 'NULL')) order by id separator ' ') from " + table;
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
    // the NULL box of Ann's empty column ticked, then to Bob, then through Bob's fields as the Tab key goes
    const bool shown = form.show("name", "Ann");
    wait(300);
    if (QCheckBox *box = form.null("c"))
        box->click();
    wait(200);
    if (QAction *go = form.act(form.rowOf("name", "Ann") == 0 ? "Go to next row" : "Go to previous row"))
        go->trigger();
    wait(300);
    const QString now = form.field("name") ? form.field("name")->text() : QString("(no field)");
    for (const char *heading : { "name", "city", "c" })
        if (QLineEdit *edit = form.field(heading))
        {
            edit->setFocus();
            emit edit->editingFinished();
        }
    wait(300);
    if (form.single)
        form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    step("Data tab, single record view: going to another row writes nothing of one row into the other",
         shown && now == "Bob" && stored == "Ann/Oslo/NULL Bob/Rome/c2", QString("the form then showed %1; the table holds [%2]").arg(now, stored));
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

void toSmokeTest::recordFormNullTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_null" : "TORA_FORM_NULL";
    m_doing = "record form " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, city varchar(20), c varchar(20))");
    otherSession("insert into " + table + " values (1, 'Oslo', 'c1'), (2, '', 'c2'), (3, 'Rome', null)");
    const QString held = m_pg ? "select string_agg(id || '/' || coalesce(city, 'NULL') || '/' || coalesce(c, 'NULL'), ' ' order by id) from " + table
                         : "select group_concat(concat(id, '/', coalesce(city, 'NULL'), '/', coalesce(c, 'NULL')) order by id separator ' ') from " + table;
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
    QStringList wrong;
    // NULL ticked on a value: the box stays ticked, the field is closed, and the row holds NULL
    const auto tick = [&](const QString &id, const char *heading)
    {
        if (!form.show("id", id))
        {
            wrong << "no row " + id;
            return;
        }
        wait(300);
        QCheckBox *box = form.null(heading);
        if (box)
            box->click();
        wait(300);
        box = form.null(heading);
        QLineEdit *edit = form.field(heading);
        const int row = form.rowOf("id", id);
        if (!box || !edit || !box->isChecked() || edit->isEnabled() || !form.value(row, heading).isNull())
            wrong << QString("row %1, %2: box ticked %3, field open %4, the row holds %5").arg(id, heading).arg(box && box->isChecked()).arg(edit && edit->isEnabled())
                  .arg(form.value(row, heading).isNull() ? QString("NULL") : "[" + form.value(row, heading).toString() + "]");
    };
    tick("1", "c");
    tick("2", "city");   // an empty text
    // a value typed where NULL was: the box shows NULL, is unticked, and the text is stored
    if (form.show("id", "3"))
    {
        wait(300);
        QCheckBox *box = form.null("c");
        const bool said = box && box->isChecked();
        if (box)
            box->click();
        wait(200);
        if (QLineEdit *edit = form.field("c"))
            form.type(edit, "new");
        wait(300);
        if (!said)
            wrong << "row 3: the box of a NULL was not ticked";
    }
    if (form.single)
        form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    step("Data tab, single record view: the NULL box stores NULL, for an empty text too, and a value typed where NULL was is stored",
         wrong.isEmpty() && stored == "1/Oslo/NULL 2/NULL/c2 3/Rome/new", wrong.join("; ") + " the table holds [" + stored + "]");
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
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
    const QPointer<QLineEdit> edit = form.field("name");
    const QPointer<QCheckBox> box = form.null("city");
    QAction *const next = form.act("Go to next row"), *const previous = form.act("Go to previous row"), *const duplicate = form.act("Duplicate an existing record");
    const bool all = shown && edit && box && next && previous && duplicate && form.single;
    data->refreshWarn();
    if (edit)
        emit edit->editingFinished();
    if (box)
        box->click();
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

// The single record view shows a row and changes none: with the mouse and the
// keys nothing is typed or ticked in it, its buttons go from row to row, and
// Delete, Add and Duplicate do to the grid's rows what they do there
void toSmokeTest::recordFormViewOnlyTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_view" : "TORA_FORM_VIEW";
    m_doing = "record form " + table;
    QString held;
    if (m_oracle)
    {
        otherSession("drop table " + table + " purge");
        otherSession("create table " + table + " as select 1 id, cast('abc' as varchar2(20)) a, cast(null as varchar2(20)) b from dual"
                     " union all select 2, 'abd', 'old' from dual union all select 3, 'abe', 'x' from dual union all select 4, 'abf', 'y' from dual");
        held = "select listagg(id || '/' || coalesce(a, 'NULL') || '/' || coalesce(b, 'NULL'), ' ') within group (order by id) from " + table;
    }
    else
    {
        otherSession("drop table if exists " + table);
        otherSession("create table " + table + " (id int primary key, a varchar(20), b varchar(20))");
        otherSession("insert into " + table + " values (1, 'abc', null), (2, 'abd', 'old'), (3, 'abe', 'x'), (4, 'abf', 'y')");
        held = m_pg ? "select string_agg(id || '/' || coalesce(a, 'NULL') || '/' || coalesce(b, 'NULL'), ' ' order by id) from " + table
               : "select group_concat(concat(id, '/', coalesce(a, 'NULL'), '/', coalesce(b, 'NULL')) order by id separator ' ') from " + table;
    }
    const auto always = qScopeGuard([=, this]() { otherSession("drop table " + table + (m_oracle ? " purge" : "")); });
    browser->refresh();
    waitQuiet(15);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
        return;
    RecordForm form(data, grid);
    toResultDataSingle *view = data->findChild<toResultDataSingle*>();
    QStringList wrong;
    // what the view shows of a and b
    const auto shows = [&]()
    {
        QStringList values;
        for (const char *heading : { "a", "b" })
        {
            QLineEdit *edit = form.field(heading);
            QCheckBox *box = form.null(heading);
            values << (!edit || !box ? QString("?") : box->isChecked() ? QString("NULL") : edit->text());
        }
        return values.join('/');
    };
    // and what the grid's row holds of them
    const auto holds = [&](int row)
    {
        QStringList values;
        for (const char *heading : { "a", "b" })
            values << (form.value(row, heading).isNull() ? QString("NULL") : form.value(row, heading).toString());
        return values.join('/');
    };
    const auto waiting = [&]() { return grid->editModel() ? grid->editModel()->changes().size() : -1; };

    // nothing in it can be typed into or ticked
    if (!view || !form.show("id", "1"))
        wrong << "the view did not show";
    else
    {
        wait(300);
        QLabel *note = data->findChild<QLabel*>("singleViewOnly");
        if (!note || !note->isVisible())
            wrong << "the view does not say that it changes nothing";
        picture("single-record-view");
        int open = 0, buttons = 0;
        for (QLineEdit *edit : view->findChildren<QLineEdit*>())
            open += !edit->isReadOnly();
        for (QCheckBox *box : view->findChildren<QCheckBox*>())
            open += box->isEnabled();
        for (QAbstractButton *button : view->findChildren<QAbstractButton*>())
            buttons += button->isVisible() && !qobject_cast<QCheckBox*>(button);
        if (open || buttons)
            wrong << QString("%1 fields and boxes are open, %2 buttons of large editors are shown").arg(open).arg(buttons);
        if (shows() != "abc/NULL")
            wrong << "the row is shown as [" + shows() + "]";
        // the mouse and the keys
        if (QLineEdit *edit = form.field("a"))
        {
            form.click(edit);
            form.keys("zz");
            form.key(Qt::Key_Backspace);
            form.key(Qt::Key_Tab, "\t");
        }
        for (const char *heading : { "a", "b" })
            if (QCheckBox *box = form.null(heading))
                form.click(box);
        if (QLineEdit *edit = form.field("b"))
        {
            form.click(edit);
            form.keys("new");
            form.key(Qt::Key_Tab, "\t");
        }
        wait(300);
        if (shows() != "abc/NULL" || holds(form.rowOf("id", "1")) != "abc/NULL" || waiting() != 0)
            wrong << QString("after clicks and keys the view shows [%1], the row holds [%2] and %3 changes wait")
                     .arg(shows(), holds(form.rowOf("id", "1"))).arg(waiting());

        // from row to row
        const int last = grid->editModel()->rowCount() - 1;
        const auto go = [&](const char *button, int row)
        {
            if (QAction *action = form.act(button))
                action->trigger();
            wait(300);
            if (view->currentRow() != row || shows() != holds(row))
                wrong << QString("%1: the view is on row %2 and shows [%3], the grid's row %4 holds [%5]")
                         .arg(button).arg(view->currentRow()).arg(shows()).arg(row).arg(holds(row));
        };
        go("Go to last row", last);
        go("Go to next row", last);
        go("Go to previous row", last - 1);
        go("Go to first row", 0);
        go("Go to previous row", 0);
        go("Go to next row", 1);
        if (waiting() != 0)
            wrong << QString("going from row to row left %1 changes").arg(waiting());
    }

    // Delete with the view open: that row goes, and the others stay as they are
    if (view && form.show("id", "2"))
    {
        wait(300);
        if (QAction *del = form.act("Delete current record"))
            del->trigger();
        waitUntil([&] { return form.rowOf("id", "2") < 0 && waiting() == 0; }, 15);
        waitQuiet(15);
        wait(300);
        QStringList left;
        for (const char *id : { "1", "3", "4" })
            left << holds(form.rowOf("id", id));
        if (form.rowOf("id", "2") >= 0 || left.join(' ') != "abc/NULL abe/x abf/y" || waiting() != 0)
            wrong << QString("Delete in the view: row 2 still there %1, the others hold [%2], %3 changes wait").arg(form.rowOf("id", "2") >= 0).arg(left.join(' ')).arg(waiting());
        if (form.single->isChecked() && shows() != holds(view->currentRow()))
            wrong << QString("after Delete the view shows [%1], its row holds [%2]").arg(shows(), holds(view->currentRow()));
    }
    else
        wrong << "the view did not show row 2";

    // Add and Duplicate with the view open: the grid comes back, and the new
    // row is typed there
    const auto fresh = [&](const char *button, const QString &id, const QString &a)
    {
        if (QAction *action = form.act(button))
            action->trigger();
        wait(800);
        waitQuiet(15);
        const int row = grid->currentIndex().row();
        if (form.single->isChecked() || !grid->isVisible() || view->isVisible() || row < 0 || !grid->editModel()->rowAdded(row))
        {
            wrong << QString("%1: the view is still open %2, the grid is shown %3, the cursor's row is new %4")
                     .arg(button).arg(form.single->isChecked()).arg(grid->isVisible()).arg(row >= 0 && grid->editModel()->rowAdded(row));
            return;
        }
        grid->editModel()->setData(grid->editModel()->index(row, form.column("id")), id, Qt::EditRole);
        if (!a.isEmpty())
            grid->editModel()->setData(grid->editModel()->index(row, form.column("a")), a, Qt::EditRole);
        data->save();
        waitUntil([&] { return waiting() == 0; }, 15);
        waitQuiet(15);
    };
    if (view && form.show("id", "1"))
    {
        wait(300);
        fresh("Add a new record", "5", "new");
    }
    if (view && form.show("id", "3"))
    {
        wait(300);
        fresh("Duplicate an existing record", "6", QString());
    }
    if (form.single)
        form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    const QString stored = otherSession(held);

    // Delete pressed again and again in the view: each time the row it shows
    // then, one row and no more, and with the last row the view closes
    QStringList counts;
    QAction *del = form.act("Delete current record");
    if (view && del && form.showRow(0))
    {
        wait(300);
        for (int press = 0; press < 8 && grid->editModel() && grid->editModel()->rowCount() > 0; ++press)
        {
            const int before = grid->editModel()->rowCount();
            del->trigger();
            waitUntil([&] { return grid->editModel()->rowCount() < before && waiting() == 0; }, 15);
            waitQuiet(15);
            wait(200);
            const int rows = grid->editModel()->rowCount();
            counts << QString::number(rows);
            if (rows > 0 && (!form.single->isChecked() || shows() != holds(view->currentRow())))
                wrong << QString("Delete again, %1 rows left: the view is open %2 and shows [%3], its row holds [%4]")
                         .arg(rows).arg(form.single->isChecked()).arg(shows(), holds(view->currentRow()));
        }
        if (form.single->isChecked() || view->isVisible() || !grid->isVisible())
            wrong << "with the last row deleted the view is still open";
    }
    else
        wrong << "the view did not show the first row";
    if (form.single)
        form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    const QString left = otherSession("select count(*) from " + table);
    step("Data tab, single record view: it shows the row and changes none, with the mouse and the keys too; First, Previous, Next and Last show "
         "their rows; Delete takes the row shown and no other, pressed again too, and the view closes with the last row; Add and Duplicate close "
         "the view and the new row is typed in the grid",
         wrong.isEmpty() && stored == "1/abc/NULL 3/abe/x 4/abf/y 5/new/NULL 6/abe/x" && counts.join(' ') == "4 3 2 1 0" && left == "0",
         QString("%1 the table held [%2]; rows left after each Delete: %3; in the table then: %4").arg(wrong.join("; "), stored, counts.join(' '), left));
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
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

    // the single record view: the field shows the digits and is closed; leaving it writes nothing
    qsizetype waiting = -1;
    if (form.show("id", "1"))
    {
        wait(300);
        QLineEdit *field = form.field("b");
        QCheckBox *box = form.null("b");
        if (!field || !field->isReadOnly() || field->text() != "41ff8042" || !box || box->isEnabled())
            wrong << QString("the form's field: read only %1, shows [%2], NULL box open %3").arg(field && field->isReadOnly())
                  .arg(field ? field->text().left(20) : QString()).arg(box && box->isEnabled());
        if (field)
        {
            field->setFocus();
            emit field->editingFinished();
        }
        if (FormEdits)
        {
            if (QLineEdit *other = form.field("t"))
                form.type(other, "new");
        }
        else
        {
            // (the column beside the bytes is changed in the grid)
            form.single->setChecked(false);
            wait(300);
            grid->editModel()->setData(cell("t"), QString("new"), Qt::EditRole);
        }
        wait(300);
        waiting = grid->editModel()->changes().size();
        form.single->setChecked(false);
        wait(300);
    }
    else
        wrong << "the form did not show";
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
    QString inForm = "no field";
    if (!FormEdits)
    {
        // (it shows what the cell took, all of it)
        if (form.show("id", "1"))
        {
            wait(300);
            if (QLineEdit *note = form.field("note"))
                inForm = ends(note->text());
            form.single->setChecked(false);
            wait(300);
        }
    }
    else if (form.show("id", "1"))
    {
        wait(300);
        if (QLineEdit *other = form.field("other"))
        {
            other->setFocus();
            other->selectAll();
            other->insert(pasted);
            emit other->editingFinished();
            wait(300);
            inForm = ends(form.value(0, "other").toString());
        }
        form.single->setChecked(false);
        wait(300);
    }
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    const QString whole = QString("%1 characters ending in Z").arg(length);
    step(FormEdits ? "Data tab: a text of 40,000 characters pasted over a short value is taken whole, in the cell and in the single record view"
                   : "Data tab: a text of 40,000 characters pasted over a short value is taken whole in the cell, and the single record view shows all of it",
         inCell == whole && inForm == whole && stored == (FormEdits ? QString("%1Z/%1Z").arg(length) : QString("%1Z/5f").arg(length)),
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

// The single record view: NULL ticked and unticked again brings the value back
void toSmokeTest::recordFormUntickTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_untick" : "TORA_FORM_UNTICK";
    m_doing = "record form " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, a varchar(20), b varchar(20), n int)");
    otherSession("insert into " + table + " values (1, 'abc', 'old', 7), (2, '', 'x', 8), (3, 'gone', 'y', 9)");
    const QString held = m_pg ? "select string_agg(id || '/' || coalesce(a, 'NULL') || '/' || coalesce(b, 'NULL') || '/' || coalesce(n::text, 'NULL'), ' ' order by id) from " + table
                         : "select group_concat(concat(id, '/', coalesce(a, 'NULL'), '/', coalesce(b, 'NULL'), '/', coalesce(n, 'NULL')) order by id separator ' ') from " + table;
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
    QStringList wrong;
    const auto said = [&](int row, const char *heading)
    {
        const QVariant value = form.value(row, heading);
        return value.isNull() ? QString("NULL") : "[" + value.toString() + "]";
    };
    // ticked, then unticked: the field shows the value again and the row holds it
    const auto there = [&](const QString &id, const char *heading, const QString &back)
    {
        if (!form.show("id", id))
        {
            wrong << "no row " + id;
            return;
        }
        wait(300);
        if (QCheckBox *box = form.null(heading))
            box->click();
        wait(300);
        const int row = form.rowOf("id", id);
        const QString ticked = said(row, heading);
        if (QCheckBox *box = form.null(heading))
            box->click();
        wait(300);
        QCheckBox *box = form.null(heading);
        QLineEdit *edit = form.field(heading);
        if (ticked != "NULL" || !box || box->isChecked() || !edit || !edit->isEnabled() || edit->text() != back || said(row, heading) != "[" + back + "]")
            wrong << QString("row %1, %2: ticked %3; unticked: box ticked %4, the field shows [%5], the row holds %6").arg(id, heading, ticked)
                  .arg(box && box->isChecked()).arg(edit ? edit->text() : QString("?"), said(row, heading));
    };
    there("1", "a", "abc");
    there("1", "n", "7");
    there("2", "a", "");   // an empty text is not NULL here
    // ticked, unticked and then typed over: the typed value
    if (form.show("id", "3"))
    {
        wait(300);
        for (int twice = 0; twice < 2; ++twice)
        {
            if (QCheckBox *box = form.null("a"))
                box->click();
            wait(300);
        }
        if (QLineEdit *edit = form.field("a"))
            form.type(edit, "new");
        wait(300);
        // ticked and left ticked: NULL
        if (QCheckBox *box = form.null("b"))
            box->click();
        wait(300);
    }
    if (form.single)
        form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    step("Data tab, single record view: NULL ticked and unticked again brings back the value, an empty text and a number too; a box left ticked stores NULL",
         wrong.isEmpty() && stored == "1/abc/old/7 2//x/8 3/new/NULL/9", wrong.join("; ") + " the table holds [" + stored + "]");
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table);
}

// The single record view, with the mouse and the keys: NULL ticked, unticked
// again, and another field typed and left with Tab, in rows of the table that
// hold one, some and no value, and in rows just added
void toSmokeTest::recordFormClicksTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_clicks" : "TORA_FORM_CLICKS";
    m_doing = "record form " + table;
    const QString row = "coalesce(a, 'NULL') || '/' || coalesce(b, 'NULL') || '/' || coalesce(c, 'NULL')";
    QString held;
    if (m_oracle)
    {
        // Oracle: a row is found by its ROWID, which the form does not show.
        // a, b and c are all it shows, so a row can be without any value.
        otherSession("drop table " + table + " purge");
        const QString text = "cast(%1 as varchar2(20))";
        otherSession("create table " + table + " as select " + text.arg("null") + " a, " + text.arg("null") + " b, " + text.arg("null") + " c from dual"
                     " union all select 'abc', 'old', null from dual union all select 'abd', 'old', null from dual"
                     " union all select 'abe', null, null from dual union all select 'abf', null, null from dual");
        held = "select listagg(" + row + ", ' ') within group (order by 1) from " + table;
    }
    else
    {
        // (the key is a field of the form too: such a row always has a value)
        otherSession("drop table if exists " + table);
        otherSession("create table " + table + " (id int primary key, a varchar(20), b varchar(20), c varchar(20))");
        otherSession("insert into " + table + " values (1, 'abc', 'old', null), (2, 'abd', 'old', null), (3, 'abe', null, null), (4, 'abf', null, null)");
        held = m_pg ? "select string_agg(" + row + ", ' ') from " + table
               : "select group_concat(concat(coalesce(a, 'NULL'), '/', coalesce(b, 'NULL'), '/', coalesce(c, 'NULL')) separator ' ') from " + table;
    }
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
    QStringList wrong;
    const QStringList headings { "a", "b", "c" };
    // the row the form shows: what it holds, and for each field T (NULL ticked) or o (open)
    int shown = -1;
    const auto state = [&]()
    {
        QStringList values;
        QString boxes;
        for (const QString &heading : headings)
        {
            const QVariant value = form.value(shown, heading);
            values << (value.isNull() ? QString("NULL") : value.toString());
            QCheckBox *box = form.null(heading);
            QLineEdit *edit = form.field(heading);
            // (a ticked box with an open field, or the other way round, is neither)
            boxes += !box || !edit ? '?' : box->isChecked() && !edit->isEnabled() ? 'T' : !box->isChecked() && edit->isEnabled() ? 'o' : '!';
        }
        return values.join('/') + " " + boxes;
    };
    QString doing;
    const auto expect = [&](const QString &after, const QString &wanted)
    {
        wait(200);
        const QString now = state();
        if (now != wanted)
            wrong << QString("%1, after %2: [%3], expected [%4]").arg(doing, after, now, wanted);
    };
    const auto box = [&](const char *heading)
    {
        if (QCheckBox *null = form.null(heading))
            form.click(null);
        else
            wrong << doing + ": no NULL box";
    };
    // a field clicked into, typed into and left with Tab
    const auto typed = [&](const char *heading, const QString &text)
    {
        QLineEdit *edit = form.field(heading);
        if (!edit)
        {
            wrong << doing + ": no field";
            return;
        }
        form.click(edit);
        if (QApplication::focusWidget() != edit)
            wrong << QString("%1: a click into the field of %2 did not give it the focus").arg(doing, heading);
        form.keys(text);
        form.key(Qt::Key_Tab, "\t");
    };
    const auto on = [&](const QString &what, int at)
    {
        doing = what;
        shown = at;
        if (!form.showRow(at))
            wrong << what + ": the form did not show";
        wait(300);
    };
    const auto without = [&]()
    {
        for (int r = 0; r < grid->editModel()->rowCount(); ++r)
            if (form.value(r, "a").isNull() && form.value(r, "b").isNull() && form.value(r, "c").isNull())
                return r;
        return -1;
    };
    const auto done = [&](const QString &name)
    {
        const QString said = wrong.join("; ");
        wrong.clear();
        return name + (said.isEmpty() ? QString() : ": " + said);
    };
    QStringList failed;
    const auto close = [&](const QString &name)
    {
        if (!wrong.isEmpty())
            failed << done(name);
    };

    // ---- no value in the row: every box says NULL
    if (m_oracle)
    {
        on("the row without a value", without());
        expect("it is shown", "NULL/NULL/NULL TTT");
        box("a");
        expect("a unticked", "NULL/NULL/NULL oTT");
        box("a");
        expect("a ticked again", "NULL/NULL/NULL TTT");
        box("b");
        typed("b", "all");
        expect("b unticked, typed and left", "NULL/all/NULL ToT");
        close("no value");
    }

    // ---- one field NULL
    on("abc/old/NULL", form.rowOf("a", "abc"));
    expect("it is shown", "abc/old/NULL ooT");
    box("a");
    expect("a ticked", "NULL/old/NULL ToT");
    typed("b", "new");
    expect("b typed and left", "NULL/oldnew/NULL ToT");
    on("abd/old/NULL", form.rowOf("a", "abd"));
    box("a");
    expect("a ticked", "NULL/old/NULL ToT");
    box("a");
    expect("a unticked", "abd/old/NULL ooT");
    typed("b", "new");
    expect("b typed and left", "abd/oldnew/NULL ooT");
    close("one NULL");

    // ---- the only value of a row made NULL: it stays NULL, and its box ticked
    on("abe/NULL/NULL", form.rowOf("a", "abe"));
    expect("it is shown", "abe/NULL/NULL oTT");
    box("a");
    expect("a ticked", "NULL/NULL/NULL TTT");
    box("b");
    typed("b", "new");
    expect("b unticked, typed and left", "NULL/new/NULL ToT");
    on("abf/NULL/NULL", form.rowOf("a", "abf"));
    box("a");
    expect("a ticked", "NULL/NULL/NULL TTT");
    box("a");
    expect("a unticked", "abf/NULL/NULL oTT");
    box("b");
    typed("b", "new");
    expect("b unticked, typed and left", "abf/new/NULL ooT");
    close("some NULL");

    // ---- a row just added: open to be typed into while it holds nothing
    const auto added = [&](const QString &what)
    {
        form.single->setChecked(false);
        wait(200);
        // (what waits is stored first: the cursor goes into the new row, and
        // leaving a row that was edited posts all that waits)
        recordFormStore(data, grid);
        if (QAction *add = form.act("Add a new record"))
            add->trigger();
        else
            wrong << what + ": no action to add a record";
        wait(300);
        int at = -1;
        for (int r = 0; r < grid->editModel()->rowCount(); ++r)
            if (grid->editModel()->rowAdded(r) && form.value(r, "a").isNull() && form.value(r, "b").isNull())
                at = r;
        on(what, at);
    };
    added("a new row, NULL ticked");
    expect("it is shown", "NULL/NULL/NULL ooo");
    typed("a", "abg");
    expect("a typed and left", "abg/NULL/NULL oTT");
    box("a");
    // (the box the user ticked stays ticked; the others are open again)
    expect("a ticked", "NULL/NULL/NULL Too");
    typed("b", "nx");
    expect("b typed and left", "NULL/nx/NULL ToT");
    // (the key, where the form shows one: without it the row cannot be stored)
    const auto keyed = [&](const QString &id)
    {
        if (m_oracle)
            return;
        box("id");
        typed("id", id);
    };
    keyed("8");
    expect("the key typed", "NULL/nx/NULL ToT");
    added("a new row, NULL ticked and unticked");
    typed("a", "abh");
    box("a");
    expect("a ticked", "NULL/NULL/NULL Too");
    box("a");
    expect("a unticked", "abh/NULL/NULL oTT");
    box("b");
    typed("b", "ny");
    expect("b unticked, typed and left", "abh/ny/NULL ooT");
    keyed("9");
    expect("the key typed", "abh/ny/NULL ooT");
    close("new row");

    form.single->setChecked(false);
    wait(300);
    recordFormStore(data, grid);
    QStringList stored = otherSession(held).split(' ');
    stored.sort();
    const QString wanted = QString(m_oracle ? "NULL/all/NULL " : "") + "NULL/new/NULL NULL/nx/NULL NULL/oldnew/NULL abd/oldnew/NULL abf/new/NULL abh/ny/NULL";
    step("Data tab, single record view, with the mouse and the keys: NULL ticked and unticked and another field typed, in rows with one, some and no value and in new rows",
         failed.isEmpty() && stored.join(' ') == wanted, failed.join(" | ") + " the table holds [" + stored.join(' ') + "]");
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
    otherSession("drop table " + table + (m_oracle ? " purge" : ""));
}

// The single record view: two fields that both hold a change are both stored
void toSmokeTest::recordFormTwoFieldsTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_form_two" : "TORA_FORM_TWO";
    m_doing = "record form " + table;
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, a varchar(20), b varchar(20), c varchar(20))");
    otherSession("insert into " + table + " values (1, 'a1', 'b1', 'c1')");
    const QString held = "select concat(a, '/', b, '/', c) from " + table;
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
    QString seen = "the form did not show";
    if (form.show("id", "1"))
    {
        wait(300);
        // typed into, and not left: nothing has said yet that these are done
        for (const char *heading : { "a", "b" })
            if (QLineEdit *edit = form.field(heading))
            {
                edit->selectAll();
                for (const QChar c : QString(heading) + "x")
                {
                    QKeyEvent press(QEvent::KeyPress, Qt::Key_A + (c.toUpper().unicode() - 'A'), Qt::NoModifier, QString(c));
                    QApplication::sendEvent(edit, &press);
                }
            }
        // the third is typed and left
        if (QLineEdit *edit = form.field("c"))
            form.type(edit, "cx");
        wait(300);
        seen = QString("the row holds %1/%2/%3").arg(form.value(0, "a").toString(), form.value(0, "b").toString(), form.value(0, "c").toString());
        form.single->setChecked(false);
        wait(300);
    }
    recordFormStore(data, grid);
    const QString stored = otherSession(held);
    step("Data tab, single record view: three fields changed and one of them left: all three are stored", stored == "ax/bx/cx", seen + "; the table holds [" + stored + "]");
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

            if (!FormEdits)
                ;
            else if (form.show("note", "micro"))
            {
                wait(300);
                if (QLineEdit *edit = form.field("note"))
                    form.type(edit, "form");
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

        if (!FormEdits)
            ;
        else if (form.show("note", "first"))
        {
            wait(300);
            if (QLineEdit *edit = form.field("note"))
                form.type(edit, "form");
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
                if (FormEdits)
                    if (QLineEdit *edit = form.field("note"))
                        form.type(edit, "form");
                wait(300);
                add->trigger();
                const int fresh = added("Add in the single record view", FormEdits ? "1 updated, 0 added, 0 deleted" : "");
                if (!FormEdits)
                {
                    // (the new row is typed into in the grid, which comes back for it)
                    if (form.single->isChecked() || !grid->isVisible())
                        wrong << "Add left the single record view open";
                }
                else if (data->findChild<toResultDataSingle*>() && data->findChild<toResultDataSingle*>()->currentRow() != fresh)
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
         wrong.isEmpty() && after == (FormEdits ? "edited form three" : "edited two three"),
         "the table holds [" + after + "]" + (wrong.isEmpty() ? QString() : " | " + wrong.join(" | ")));
    if (data && data->hasUncommitted())
        data->rollbackPosted();
    wait(300);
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
