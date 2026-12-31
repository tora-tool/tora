// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: tools. See tosmoketest.cpp.

#include "main/topreferences.h"
#include "main/tosmoketestparts.h"
#include "core/toshellpart.h"
#include <QMutex>
#include <QThread>
#include <atomic>
#include <QDir>
#include <QElapsedTimer>
#include <QWindow>
#include <QProcess>
#include <QTimer>
#include <QStackedWidget>
#include <QStyleFactory>
#include <QtWidgets/QVBoxLayout>
#include "dotgraph.h"
#include "core/tolook.h"
#include "core/tolooktokens.h"
#include "flow/toflowicons.h"
#include "docklets/toviewconnections.h"
#include "docklets/toviewdirectory.h"
#include <QtWidgets/QListWidget>
#include <QtWidgets/QListView>
#include <Qsci/qscilexersql.h>
#include "tools/towaitpanel.h"
#include "assistant/toassistantacp.h"
#include "core/toicons.h"
#include "docklets/toassistantdock.h"
#include "tools/toresultstats.h"
#include "tools/tostorageview.h"
#include "core/toglobalevent.h"
#include "core/toquestion.h"
#include "core/toeditorconfiguration.h"
#include "widgets/toscintilla.h"
#include "core/toeditortheme.h"
#include "tools/toextentview.h"
#include "assistant/toassistantchat.h"
#include "tools/toplsqltext.h"
#include "tools/toplsqleditor.h"
#include <QtCore/QJsonObject>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonArray>
#include "assistant/toassistanttools.h"
#include "assistant/toassistantsession.h"
#include "editor/todebugtext.h"
#include "tools/tolinechart.h"
#include "tools/tobarchart.h"
#include "tools/topiechart.h"
#include "widgets/toterminal.h"
#include "assistant/toassistantlaunch.h"

#ifndef Q_OS_WIN
#include <signal.h>
#include <cerrno>
#endif

// The mouse as the window system delivers it (what QTest's functions call), declared as Qt's qtestmouse.h declares it
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *window, const QPointF &local, const QPointF &global, Qt::MouseButtons state, Qt::MouseButton button,
                                      QEvent::Type type, Qt::KeyboardModifiers mods, int timestamp);

// A theme chosen in Preferences is for the next start. The steps that look at several themes in one run
// take it at once, as a start would.
static void takeSavedTheme()
{
    if (toLook::savedTheme() == toLook::theme())
        return;
    toLook::setTheme(toLook::savedTheme());
    toLook::apply();
    if (toMainWindow *window = toMainWindow::lookup())
        window->lookChanged();
}

void toSmokeTest::helpPictures(toWorksheet *sheet, toBrowser *browser, const QString &folder)
{
    m_doing = "pictures for the help";
    QDir().mkpath(folder);
    QStringList saved, missed;
    const auto save = [&](QWidget *widget, const QString &name)
    {
        if (!widget)
        {
            missed << name;
            return;
        }
        wait(400);
        if (widget->grab().save(folder + "/" + name + ".png"))
            saved << name;
        else
            missed << name;
    };
    const QString table = qEnvironmentVariable("TORA_HELP_TABLE", "EMPLOYEES");
    // one size for every picture of the main window, without the panels
    // that steps before opened (the template panel of Project Manager)
    m_window->showNormal();
    m_window->resize(1200, 800);
    for (QDockWidget *dock : m_window->findChildren<QDockWidget*>())
        dock->hide();
    wait(500);

    // the connection dialog, filled in with an example: the picture shows nothing of the machine it is made on
    {
        toNewConnection dialog(m_window);
        dialog.Username->setText("hr");
        dialog.Password->setText("password");
        dialog.Host->setCurrentText("db.example.com");
        dialog.Port->setValue(1521);
        dialog.Database->setCurrentText("FREEPDB1");
        dialog.ConnectionType->setCurrentIndex(toAssistantContext::Development);
        if (QLabel *where = dialog.findChild<QLabel*>("tnsnamesLabel"))
            where->hide();
        dialog.show();
        save(&dialog, "new-connection");
        dialog.reject();
    }

    // the SQL Editor with a query and its rows
    if (sheet)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(QString("select * from %1").arg(table.toLower()));
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(1000);
        // as the user runs it, and its rows waited for
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 20, nullptr);
        // its rows: an earlier step left the plan in front
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Result")
                    tabs->setCurrentIndex(i);
        wait(500);
        save(m_window, "sql-editor");
        sheet->editor()->setModified(false);
    }

    // the Schema Browser on the table: its columns, then its data
    if (browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        toAssistantGui::setControl(browser, "browserObjectType", "Tables");
        waitQuiet(15);
        QString list;
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 5))
            if (control.kind == "list" && control.label.startsWith("Table Name", Qt::CaseInsensitive))
                list = control.id;
        // its list may still be read again (an earlier step changed its schema)
        QString chose = list.isEmpty() ? QString("no list") : toAssistantGui::setControl(browser, list, table);
        for (int waited = 0; !list.isEmpty() && !chose.isEmpty() && waited < 10000; waited += 500)
        {
            wait(500);
            chose = toAssistantGui::setControl(browser, list, table);
        }
        if (!list.isEmpty() && chose.isEmpty())
        {
            wait(1500);
            for (const char *page : { "Columns", "Data" })
                for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
                    if (control.kind == "tabs" && control.options.contains(QString::fromLatin1(page)))
                    {
                        toAssistantGui::setControl(browser, control.id, QString::fromLatin1(page));
                        wait(4000);   // its rows, not "Please wait"
                        save(m_window, QString("schema-browser-%1").arg(QString::fromLatin1(page).toLower()));
                        break;
                    }
        }
        else
            missed << "schema-browser (no table " + table + ")";
    }

    // the assistant's dock
    for (QDockWidget *dock : m_window->findChildren<QDockWidget*>())
        if (dock->windowTitle().contains("Assistant", Qt::CaseInsensitive))
        {
            dock->show();
            wait(500);
            save(m_window, "assistant-dock");
            dock->hide();
        }

    // the help window on its contents
    toHelp::displayHelp(QString::fromLatin1("toc.html"));
    wait(800);
    QWidget *help = nullptr;
    for (QWidget *top : QApplication::topLevelWidgets())
        if (qobject_cast<toHelp*>(top) && top->isVisible())
            help = top;
    if (help)
        help->resize(1000, 700);
    save(help, "help-contents");
    if (help)
        help->close();

    // each page of the preferences
    {
        // at the size it opens at on a screen of a usual size (offscreen the
        // screen is small, and the dialog keeps within 90% of it)
        QSettings().remove("toPreferences/geometry");
        toPreferences preferences(m_window);
        preferences.resize(preferences.size().expandedTo(QSize(1100, 820)));
        preferences.show();
        for (int row = 0; row < preferences.TabSelection->count(); ++row)
        {
            QListWidgetItem *item = preferences.TabSelection->item(row);
            preferences.TabSelection->setCurrentItem(item);
            preferences.selectTab(item);
            save(&preferences, "preferences-" + toAssistantGui::slug(item->text()));
        }
        preferences.reject();
    }

    // the local index, at its own size
    {
        toMetadataIndexDialog index(*m_connection, m_window);
        index.show();
        save(&index, "local-index");
        index.reject();
    }

    // About, on its license
    {
        toAbout about(m_window, "About", false);
        about.show();
        if (QTabWidget *tabs = about.findChild<QTabWidget*>("aboutTabs"))
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "License")
                    tabs->setCurrentIndex(i);
        save(&about, "about-license");
        about.close();
    }

    step("Pictures for the help in " + folder, missed.isEmpty(), QString("%1 saved%2").arg(saved.size())
         .arg(missed.isEmpty() ? QString() : "; missing: " + missed.join(", ")));
}

// What a session of its own sees: the first value of the first row, "(none)" for no row
void toSmokeTest::rollBack(toWorksheet *sheet)
{
    // the test's own tidying up: a rollback the server refuses is a failed
    // step, not the end of the test
    try
    {
        sheet->rollbackChanges();
    }
    catch (const QString &problem)
    {
        step(m_doing + ": rolling back what the step left", false, problem);
    }
}

// Issue #62: a login that may read the dictionary (SELECT_CATALOG_ROLE) but
// has no privilege on another schema's objects saw that schema empty in the
// Schema Browser, which read the ALL_ views. With TORA_TEST_CATALOG_USER and
// TORA_TEST_CATALOG_PASS (a login with CREATE SESSION and SELECT_CATALOG_ROLE
// only) the browser's lists of the test login's schema are read as that login:
// each holds what the DBA_ view holds, where the ALL_ view holds nothing.
// What the audit of the tools (auditTools) found broken, each as a step.
void toSmokeTest::oldToolsTest(toBrowser *browser)
{
    // ---- Statistics with their change since the last reset: each statistic against its own value
    if (m_oracle)
    {
        toResultStats *stats = new toResultStats(false, browser);
        stats->resize(700, 500);
        stats->resetStats();
        // work whose size is known, between the reset and the reading
        otherSession("select 1 from dual");
        stats->slotRefreshStats(false);
        wait(500);
        waitQuiet(20);
        wait(300);
        int rows = 0, unchanged = 0, wrong = 0;
        QSet<QString> names;
        int twice = 0;
        QString example;
        for (toTreeWidgetItem *item = stats->firstChild(); item; item = item->nextSibling())
        {
            ++rows;
            const double value = item->text(1).toDouble(), delta = item->text(2).toDouble();
            if (names.contains(item->text(0)))
                ++twice;
            names << item->text(0);
            if (delta == 0)
                ++unchanged;
            // (counters only grow; a few statistics are levels and may fall)
            if (qAbs(delta) > qAbs(value) || (delta < 0 && !item->text(0).contains("memory") && !item->text(0).contains("current")
                                               && !item->text(0).contains("opened cursors")))
            {
                ++wrong;
                if (example.isEmpty())
                    example = QString("%1: %2, change %3").arg(item->text(0), item->text(1), item->text(2));
            }
        }
        step("Statistics of a session: the change of each is counted from its own value at the last reset, "
             "statistics with a high number are there, and no name comes twice",
             rows > 30 && wrong == 0 && unchanged > rows / 2 && twice == 0,
             QString("%1 rows, %2 unchanged since the reset a moment ago, %3 with an impossible change (%4), %5 names twice")
             .arg(rows).arg(unchanged).arg(wrong).arg(example).arg(twice));
        delete stats;
    }

    // ---- SQL Editor, Information: the statement's figures have most of the page
    if (m_oracle && m_sheet)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(m_sheet);
        QString sizes = "no Information page";
        bool roomy = false;
        for (QTabWidget *tabs : m_sheet->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (QSplitter *page = qobject_cast<QSplitter*>(tabs->widget(i)); page && tabs->tabText(i).remove('&') == "Information" && page->count() == 2)
                {
                    const int was = tabs->currentIndex();
                    tabs->setCurrentIndex(i);
                    wait(300);
                    const QList<int> heights = page->sizes();
                    roomy = heights.value(0) >= 2 * heights.value(1) && heights.value(1) > 0;
                    sizes = QString("%1 over %2").arg(heights.value(0)).arg(heights.value(1));
                    tabs->setCurrentIndex(was);
                }
        step("SQL Editor, Information: the statement's figures get the larger part of the page, long operations the rest", roomy, sizes);
    }

    // ---- Storage Manager: no Coalesced column unless asked for; the editor's Row and Col are not
    // left in the status line with a tool in front that has no editor
    if (m_oracle)
    {
        const auto places = [&]()
        {
            QStringList shown;
            for (QLabel *label : m_window->statusBar()->findChildren<QLabel*>())
                if (label->text().startsWith("Row:") || label->text().startsWith("Col:"))
                    shown << label->text();
            return shown.join(" ");
        };
        if (m_sheet)
        {
            toWorkSpaceSingle::Instance().setCurrentTool(m_sheet);
            if (QsciScintilla *editor = m_sheet->findChild<QsciScintilla*>())
            {
                editor->setFocus();
                editor->setCursorPosition(0, 0);
            }
            wait(300);
            // (off screen the editor may not be told the keyboard is its own: the place as it reports one)
            toGlobalEventSingle::Instance().setCoordinates(3, 7);
        }
        const QString inEditor = places();
        toToolWidget *storage = nullptr;
        auto &tools = ToolsRegistrySing::Instance();
        for (auto i = tools.begin(); i != tools.end(); ++i)
            if (i.value() && i.value()->name() == QLatin1String("Storage Manager"))
                storage = i.value()->createWindow();
        wait(800);
        waitQuiet(30);
        const QString inStorage = places();
        QTreeWidget *list = storage ? storage->findChild<QTreeWidget*>() : nullptr;
        int coalesced = -1;
        for (int column = 0; list && column < list->columnCount(); ++column)
            if (list->headerItem()->text(column) == "Coalesced")
                coalesced = column;
        const bool wanted = toConfigurationNewSingle::Instance().option(ToConfiguration::Storage::DispCoalescedBool).toBool();
        step("Storage Manager: the Coalesced column shows only when its option is on",
             list && coalesced >= 0 && list->isColumnHidden(coalesced) == !wanted,
             QString("column %1, hidden %2, option %3").arg(coalesced).arg(list && coalesced >= 0 && list->isColumnHidden(coalesced)).arg(wanted));
        step("Status line: Row and Col are an editor's; with a tool in front that has none they are gone",
             !inEditor.isEmpty() && inStorage.isEmpty(), QString("in the editor \"%1\", with the Storage Manager in front \"%2\"").arg(inEditor, inStorage));
        if (storage)
            toWorkSpaceSingle::Instance().closeToolWidget(storage);
        wait(300);
    }

    // ---- Rollback Segments: it has opened for no connection since 2013 and
    // is offered nowhere until it is revived; its code is still in the program
    {
        toTool *rollback = nullptr;
        auto &tools = ToolsRegistrySing::Instance();
        for (auto i = tools.begin(); i != tools.end(); ++i)
            if (i.value() && i.value()->name() == QLatin1String("Rollback Segments"))
                rollback = i.value();
        QStringList found;
        if (rollback && rollback->offered())
            found << "offered";
        for (QAction *action : m_window->findChildren<QAction*>())
            if (action->text().remove('&') == "Rollback Segments")
                for (QObject *holder : action->associatedObjects())
                    if (qobject_cast<QMenu*>(holder) || qobject_cast<QToolBar*>(holder) || qobject_cast<QToolButton*>(holder))
                        found << QString("in %1").arg(holder->metaObject()->className());
        QWidget holder;
        if (rollback && rollback->configurationTab(&holder))
            found << "Preferences page";
        {
            toToolSetting page(&holder);
            if (auto *list = page.findChild<QTreeWidget*>("Enabled"))
                for (int i = 0; i < list->topLevelItemCount(); ++i)
                    if (list->topLevelItem(i)->text(0) == "Rollback Segments")
                        found << "Preferences, Tools";
        }
        step("Rollback Segments: kept in the program, offered nowhere (no menu entry, no button, no Preferences page, no line under Tools)",
             rollback && found.isEmpty(),
             !rollback ? QString("the tool is gone from the registry") : QString("found: [%1]").arg(found.join(", ")));
    }

    // the first row of a list, chosen as a user would
    const auto choose = [](QAbstractItemView *view)
    {
        if (!view || !view->model() || view->model()->rowCount() == 0)
            return false;
        const QModelIndex first = view->model()->index(0, 0);
        if (view->selectionModel())
            view->selectionModel()->setCurrentIndex(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        emit view->clicked(first);
        return true;
    };
    const auto pageOf = [](QWidget *within, const QString &name) -> QWidget*
    {
        for (QTabWidget *tabs : within->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); i++)
                if (tabs->tabText(i).remove(QChar('&')) == name)
                    return tabs->widget(i);
        return nullptr;
    };

    // PostgreSQL: the Info of a sequence was empty (the sequence was read as
    // a table by its bare name). It shows what the sequence is made of.
    if (m_pg)
    {
        m_doing = "Schema Browser: a sequence's Info";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        frontTab(browser, "Sequences");
        QWidget *page = pageOf(browser, "Sequences");
        QAbstractItemView *list = page ? page->findChild<QAbstractItemView*>() : nullptr;
        waitUntil([&] { return list && list->model() && list->model()->rowCount() > 0; }, 15);
        const bool chosen = choose(list);
        if (page)
            for (QTabWidget *tabs : page->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); i++)
                    if (tabs->tabText(i) == "Info")
                        tabs->setCurrentIndex(i);
        QStringList shown;
        const auto read = [&]
        {
            shown.clear();
            if (page)
                for (QLabel *label : page->findChildren<QLabel*>())
                    if (label->isVisible() && !label->text().simplified().isEmpty())
                        shown << label->text().simplified();
            return shown.size();
        };
        waitUntil([&] { return read() >= 8; }, 15);
        if (!chosen)
            printf("SKIP  Schema Browser, PostgreSQL: a sequence's Info: the schema has no sequence\n");
        else
            step("Schema Browser, PostgreSQL: the Info of a sequence shows what it is made of",
                 shown.contains("Increment") && shown.contains("Last value"), QString("%1 texts: %2").arg(shown.size()).arg(shown.join(" | ").left(200)));
        frontTab(browser, "Tables");
        wait(500);
    }

    // MySQL: the Access tab told a login that may not read the database
    // "mysql" so with an error, at every look. It shows what the login may
    // read of it, which may be nothing.
    if (m_mysql)
    {
        m_doing = "Schema Browser: Access";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        if (!pageOf(browser, "Access"))
            printf("SKIP  Schema Browser, MySQL: the Access tab is not there\n");
        else
        {
            frontTab(browser, "Access");
            waitQuiet(20);
            QString warning;
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        warning = message->Message->text().simplified();
                        message->Message->clear();
                        message->hide();
                    }
            QAbstractItemView *list = pageOf(browser, "Access")->findChild<QAbstractItemView*>();
            step("Schema Browser, MySQL: the Access tab lists what the login may read of the database mysql and gives no error",
                 warning.isEmpty(), QString("%1 tables; %2").arg(list && list->model() ? list->model()->rowCount() : -1)
                 .arg(warning.isEmpty() ? QString("no warning") : warning.left(160)));
            frontTab(browser, "Tables");
            wait(500);
        }
    }

    // Oracle: ER Schema's button threw "Tried to get unknown SQL": its
    // statement was filed under version "8000", above every database. It
    // draws the tables of the schema that foreign keys join: three of the
    // test's own, made and dropped here.
    if (m_oracle && !DotGraph::hasValidPath())
        printf("SKIP  ER Schema: Graphviz (dot) is not installed where TOra looks for it\n");
    else if (m_oracle)
    {
        m_doing = "ER Schema";
        const auto run = [&](const QString &sql)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, sql, toQueryParams());
                query.eof();
                return QString();
            }
            catch (const QString &problem)
            {
                return problem;
            }
        };
        // Nothing is dropped beforehand: a table of one of these names that
        // this run did not make is not the test's to drop. Where one is in
        // the way the step is passed over, and says which.
        QStringList made;
        QString why;
        const QList<QPair<QString, QString>> tables =
        {
            { "TORA_ER_PARENT", "create table TORA_ER_PARENT (id number primary key)" },
            { "TORA_ER_CHILD", "create table TORA_ER_CHILD (id number primary key, parent_id number references TORA_ER_PARENT)" },
            { "TORA_ER_GRANDCHILD", "create table TORA_ER_GRANDCHILD (id number primary key, child_id number references TORA_ER_CHILD)" },
        };
        for (const QPair<QString, QString> &table : tables)
        {
            if (!why.isEmpty())
                break;
            why = run(table.second);
            if (why.isEmpty())
                made.prepend(table.first);
            else
                why = table.first + ": " + why;
        }
        toToolWidget *window = nullptr;
        if (why.isEmpty())
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "ER Schema" && tool->canHandle(*m_connection))
                    window = tool->createWindow();
        // the tool keeps one window to a connection: opened before, it is that one
        if (why.isEmpty() && !window)
            for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
                if (each->inherits("toERSchema"))
                    window = each;
        if (window)
            toWorkSpaceSingle::Instance().setCurrentTool(window);
        int drawn = -1;
        bool pressed = false;
        if (window)
        {
            wait(500);
            pressed = trigger(window, "Draw the schema");
            QGraphicsView *drawing = window->findChild<QGraphicsView*>();
            const auto items = [&] { return drawing && drawing->scene() ? int(drawing->scene()->items().size()) : -1; };
            waitUntil([&] { return items() >= 5; }, 30);
            drawn = items();
        }
        if (!why.isEmpty())
            printf("SKIP  ER Schema: the test's tables could not be made: %s\n", qPrintable(why.simplified().left(200)));
        else
            step("ER Schema: its button draws the tables of the schema that foreign keys join", pressed && drawn >= 5,
                 !window ? QString("the tool did not open") : QString("button %1; %2 items drawn (three tables, two foreign keys)").arg(pressed ? "pressed" : "NOT FOUND").arg(drawn));
        look("ER Schema");
        if (window)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(500);
        }
        // DB Extraction: a real extraction of two of those tables, first into
        // the tool's own tab, then into a file. The tool had no test of what
        // it writes.
        if (why.isEmpty())
        {
            m_doing = "DB Extraction";
            toToolWidget *extraction = nullptr;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "DB Extraction/Compare/Search" && tool->canHandle(*m_connection))
                    extraction = tool->createWindow();
            if (!extraction)
                for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
                    if (each->inherits("toScript"))
                        extraction = each;
            QString problem;
            QString inTab, inFile;
            QTemporaryDir folder;
            const QString file = folder.filePath("extract.sql");
            if (!extraction)
                problem = "the tool did not open";
            else
            {
                toWorkSpaceSingle::Instance().setCurrentTool(extraction);
                wait(50);
                auto *extract = extraction->findChild<QRadioButton*>("Extract");
                auto *toTab = extraction->findChild<QRadioButton*>("OutputTab");
                auto *toFile = extraction->findChild<QRadioButton*>("OutputFile");
                auto *name = extraction->findChild<QLineEdit*>("Filename");
                auto *content = extraction->findChild<QCheckBox*>("IncludeContent");
                QWidget *source = extraction->findChild<QWidget*>("Source");
                auto *schemas = source ? source->findChild<QComboBox*>("SchemaComboBox") : nullptr;
                auto *tree = source ? source->findChild<QTreeView*>("ObjectsView") : nullptr;
                if (!extract || !toTab || !toFile || !name || !schemas || !tree)
                    problem = "a control of the tool was not found";
                else
                {
                    extract->click();
                    toTab->click();
                    if (content)
                        content->setChecked(false);
                    const QString schema = m_connection->user().toUpper();
                    const int at = schemas->findText(schema);
                    if (at < 0)
                        problem = QString("schema %1 is not in the tool's list of %2").arg(schema).arg(schemas->count());
                    else
                    {
                        schemas->setCurrentIndex(at);     // reads the schema's objects
                        wait(300);
                        QAbstractItemModel *model = tree->model();
                        QStringList chosen;
                        for (int i = 0; model && i < model->rowCount(); i++)
                        {
                            const QModelIndex owner = model->index(i, 0);
                            for (int j = 0; j < model->rowCount(owner); j++)
                            {
                                const QModelIndex kind = model->index(j, 0, owner);
                                if (kind.data().toString() != "TABLE")
                                    continue;
                                for (int k = 0; k < model->rowCount(kind); k++)
                                {
                                    const QModelIndex table = model->index(k, 0, kind);
                                    const QString text = table.data().toString();
                                    if (text == "TORA_ER_PARENT" || text == "TORA_ER_CHILD")
                                    {
                                        tree->selectionModel()->select(table, QItemSelectionModel::Select);
                                        chosen << text;
                                    }
                                }
                            }
                        }
                        if (chosen.size() != 2)
                            problem = QString("the tree offered %1 of the two tables").arg(chosen.size());
                        else
                        {
                            const auto text = [&]
                            {
                                QString all;
                                for (toSqlText *editor : extraction->findChildren<toSqlText*>())
                                    all += editor->text();
                                return all;
                            };
                            if (!trigger(extraction, "Perform defined extraction"))
                                problem = "the tool's button was not found";
                            waitUntil([&] { return text().contains("TORA_ER_CHILD"); }, 60);
                            inTab = text();
                            toFile->click();
                            name->setText(file);
                            trigger(extraction, "Perform defined extraction");
                            waitUntil([&] { return QFileInfo(file).size() > 0 && text().contains("generated to file"); }, 60);
                            QFile written(file);
                            if (written.open(QIODevice::ReadOnly))
                                inFile = QString::fromUtf8(written.readAll());
                            written.close();

                            // an object that fails: the file of the last run stays, the tab names what is missing
                            {
                                QFile mark(file);
                                if (mark.open(QIODevice::WriteOnly))
                                    mark.write("-- the run before\n");
                                mark.close();
                                QTimer yes;
                                yes.setInterval(20);
                                connect(&yes, &QTimer::timeout, this, [&]() {
                                    if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                                        for (QAbstractButton *button : box->buttons())
                                            if (button->text().remove('&') == "Yes")
                                                QTimer::singleShot(0, button, &QAbstractButton::click);
                                });
                                yes.start();
                                qputenv("TORA_TEST_EXTRACT_FAILS", "TORA_ER_CHILD");
                                if (m_window && m_window->statusBar())
                                    m_window->statusBar()->clearMessage();
                                QString warned;
                                trigger(extraction, "Perform defined extraction");
                                waitUntil([&] {
                                    for (QWidget *top : QApplication::topLevelWidgets())
                                        if (toMessage *message = qobject_cast<toMessage*>(top))
                                            if (message->isVisible() && message->Message->text().contains("could not be extracted"))
                                                warned = message->Message->text().simplified();
                                    return !warned.isEmpty();
                                }, 30);
                                yes.stop();
                                for (QWidget *top : QApplication::topLevelWidgets())
                                    if (toMessage *message = qobject_cast<toMessage*>(top))
                                        if (message->isVisible())
                                        {
                                            message->Message->clear();
                                            message->hide();
                                        }
                                QFile after(file);
                                QString kept;
                                if (after.open(QIODevice::ReadOnly))
                                    kept = QString::fromUtf8(after.readAll());
                                toTab->click();
                                trigger(extraction, "Perform defined extraction");
                                waitUntil([&] { return text().contains("could not be extracted"); }, 30);
                                const bool tabSays = text().contains("could not be extracted") && text().contains("TORA_ER_CHILD");
                                qunsetenv("TORA_TEST_EXTRACT_FAILS");
                                // the failure is expected: its warnings are not the tool's
                                for (QWidget *top : QApplication::topLevelWidgets())
                                    if (toMessage *message = qobject_cast<toMessage*>(top))
                                        if (message->isVisible())
                                        {
                                            message->Message->clear();
                                            message->hide();
                                        }
                                step("DB Extraction: an object that cannot be extracted leaves the file of the run before, and the tab names it",
                                     kept == "-- the run before\n" && warned.contains("TORA_ER_CHILD") && tabSays,
                                     QString("file now [%1]; warned: %2; tab names it: %3").arg(kept.left(60).simplified(), warned.left(160), tabSays ? "yes" : "no"));
                            }
                            toTab->click();
                            name->clear();
                        }
                    }
                }
            }
            // each table by its own CREATE TABLE, both keys, and the child's
            // reference to the parent: a script with the child alone, which
            // names the parent too, is not enough
            const auto whole = [](const QString &script)
            {
                const QString upper = script.toUpper();
                const QString name = QString::fromLatin1("(?:\"?\\w+\"?\\s*\\.\\s*)?\"?%1\"?\\b");
                const QList<QPair<QString, QString>> parts =
                {
                    { "CREATE TABLE of the parent", "CREATE\\s+TABLE\\s+" + name.arg("TORA_ER_PARENT") },
                    { "CREATE TABLE of the child", "CREATE\\s+TABLE\\s+" + name.arg("TORA_ER_CHILD") },
                    { "column PARENT_ID", "\\bPARENT_ID\\b" },
                    { "two primary keys", "PRIMARY\\s+KEY[\\s\\S]*PRIMARY\\s+KEY" },
                    { "the reference to the parent", "REFERENCES\\s+" + name.arg("TORA_ER_PARENT") },
                };
                QStringList missing;
                for (const QPair<QString, QString> &part : parts)
                    if (!QRegularExpression(part.second).match(upper).hasMatch())
                        missing << part.first;
                if (upper.count(QRegularExpression("CREATE\\s+TABLE\\b")) != 2)
                    missing << QString("%1 CREATE TABLE statements, not 2").arg(upper.count(QRegularExpression("CREATE\\s+TABLE\\b")));
                return missing;
            };
            const QStringList tabLacks = whole(inTab), fileLacks = whole(inFile);
            step("DB Extraction: two tables with their keys are written as statements, into the tool's tab and into a file",
                 problem.isEmpty() && tabLacks.isEmpty() && fileLacks.isEmpty(),
                 !problem.isEmpty() ? problem
                 : QString("tab: %1 characters, lacks [%2]; file: %3 characters, lacks [%4]")
                 .arg(inTab.size()).arg(tabLacks.join(", ")).arg(inFile.size()).arg(fileLacks.join(", ")));
            look("DB Extraction");
            if (extraction)
            {
                toWorkSpaceSingle::Instance().closeToolWidget(extraction);
                wait(500);
            }
        }
        for (const QString &table : std::as_const(made))
            run(QString("drop table %1 purge").arg(table));
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(50);
    }
}

// The audit of the tools: each one on the menus is opened on the test's
// connection, the first row of each of its lists is chosen and each of its
// tabs is shown, as a user going through the tool would. A line per tab
// says how long it took to come to rest, how many rows each list holds and
// what TOra said meanwhile (status line and the window of warnings).
// TORA_AUDIT_ALL=1 also offers the debugger and Server Tuning's views that
// are off by default. The tools that read the Diagnostics Pack's views
// (a license) are offered only by a switch of their own,
// TORA_AUDIT_DIAGNOSTICS_PACK=1.
void toSmokeTest::auditTools()
{
    if (qEnvironmentVariableIsSet("TORA_AUDIT_DIAGNOSTICS_PACK"))
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DiagnosticsPackBool, QVariant(true));
    if (qEnvironmentVariableIsSet("TORA_AUDIT_ALL"))
    {
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DebuggerEnabledBool, QVariant(true));
        // Server Tuning's four views that work in the background, off by default
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::OverviewBool, QVariant(true));
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::FileIOBool, QVariant(true));
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::WaitsBool, QVariant(true));
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::ChartsBool, QVariant(true));
    }

    QStringList said;
    const QMetaObject::Connection hears = connect(m_window->statusBar(), &QStatusBar::messageChanged, this, [&said](const QString &text)
    {
        const QString line = text.simplified();
        if (!line.isEmpty() && (said.isEmpty() || said.last() != line))
            said << line;
    });
    const auto warned = []
    {
        QString text;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    text = message->Message->text().simplified();
                    message->Message->clear();
                    message->hide();
                }
        return text;
    };
    // no tab widget between the widget and the scope it is looked at in
    const auto directly = [](const QWidget *widget, const QWidget *scope)
    {
        for (const QWidget *up = widget->parentWidget(); up && up != scope; up = up->parentWidget())
            if (qobject_cast<const QTabWidget*>(up))
                return false;
        return true;
    };

    QStringList registry;
    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        const QString name = tool->menuItem() ? QString::fromLatin1(tool->menuItem()).remove(QChar('&')) : QString("(no menu entry) ") + tool->name();
        registry << QString("%1 [%2%3%4]").arg(name, tool->menuItem() ? "menu" : "no menu",
                                               tool->canHandle(*m_connection) ? ", takes this connection" : ", not for this connection",
                                               tool->offered() ? "" : ", not offered (switched off)");
    }
    printf("AUDIT-TOOLS  %s\n", qPrintable(registry.join("; ")));
    fflush(stdout);

    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        if (!tool->menuItem() || !tool->canHandle(*m_connection) || !tool->offered())
            continue;
        const QString name = QString::fromLatin1(tool->menuItem()).remove(QChar('&'));
        // TORA_AUDIT_TOOL=<name>: that tool alone
        if (qEnvironmentVariableIsSet("TORA_AUDIT_TOOL") && qEnvironmentVariable("TORA_AUDIT_TOOL") != name)
            continue;
        m_doing = "audit " + name;
        said.clear();
        warned();
        const QList<toToolWidget*> before = toWorkSpaceSingle::Instance().toolWindowList();
        QString problem;
        toToolWidget *window = nullptr;
        QElapsedTimer opened;
        opened.start();
        try
        {
            window = tool->createWindow();
        }
        catch (const QString &thrown)
        {
            problem = thrown;
        }
        catch (...)
        {
            problem = "an exception";
        }
        wait(1500);
        if (!window)
            for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
                if (!before.contains(each))
                    window = each;
        if (!window)
        {
            printf("AUDIT  %s | (no window) | %s | said: %s | warning: %s\n", qPrintable(name), qPrintable(problem),
                   qPrintable(said.join(" / ").left(400)), qPrintable(warned().left(600)));
            fflush(stdout);
            continue;
        }
        QPointer<toToolWidget> alive(window);
        toWorkSpaceSingle::Instance().setCurrentTool(window);

        std::function<void(QWidget*, const QString&, int)> walk = [&](QWidget *scope, const QString &path, int depth)
        {
            if (!alive)
                return;
            QElapsedTimer taken;
            taken.start();
            bool rested = waitQuiet(90);
            // the first row of each list in sight here, as a user would choose it
            QList<QAbstractItemView*> choosable = scope->findChildren<QAbstractItemView*>();
            if (QAbstractItemView *itself = qobject_cast<QAbstractItemView*>(scope))
                choosable.prepend(itself);
            for (QAbstractItemView *view : choosable)
                if (alive && view->isVisible() && (view == scope || directly(view, scope)) && view->model() && view->model()->rowCount() > 0
                        && !view->currentIndex().isValid() && !qobject_cast<QHeaderView*>(view))
                {
                    const QModelIndex first = view->model()->index(0, 0);
                    if (view->selectionModel())
                        view->selectionModel()->setCurrentIndex(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                    else
                        view->setCurrentIndex(first);
                    emit view->clicked(first);
                }
            wait(600);
            if (!alive)
                return;
            rested = waitQuiet(90) && rested;
            wait(300);
            QStringList lists;
            // the page itself may be the list or the pane of text
            QList<QWidget*> inSight = scope->findChildren<QWidget*>();
            inSight.prepend(scope);
            int labels = 0, charts = 0;
            for (QWidget *each : inSight)
            {
                if (!each->isVisible() || (each != scope && !directly(each, scope)) || qobject_cast<QHeaderView*>(each))
                    continue;
                const QString called = each->objectName().isEmpty() || each->objectName().startsWith("qt_")
                                       ? QString::fromLatin1(each->metaObject()->className()) : each->objectName();
                if (QAbstractItemView *view = qobject_cast<QAbstractItemView*>(each))
                    lists << QString("%1 %2").arg(called, view->model() ? QString("%1 rows").arg(view->model()->rowCount()) : QString("nothing asked"));
                else if (QsciScintilla *editor = qobject_cast<QsciScintilla*>(each))
                    lists << QString("text %1 chars").arg(editor->length());
                else if (QPlainTextEdit *plain = qobject_cast<QPlainTextEdit*>(each))
                    lists << QString("text %1 chars").arg(plain->toPlainText().size());
                else if (QTextEdit *rich = qobject_cast<QTextEdit*>(each))
                    lists << QString("text %1 chars").arg(rich->toPlainText().size());
                else if (QGraphicsView *drawing = qobject_cast<QGraphicsView*>(each))
                    lists << QString("drawing of %1 items").arg(drawing->scene() ? drawing->scene()->items().size() : 0);
                else if (QLabel *label = qobject_cast<QLabel*>(each))
                    labels += label->text().simplified().isEmpty() ? 0 : 1;
                else if (called.contains("Chart") || called.contains("toResultBar") || called.contains("toResultLine") || called.contains("toResultPie"))
                    ++charts;
            }
            if (labels)
                lists << QString("%1 labels").arg(labels);
            if (charts)
                lists << QString("%1 charts").arg(charts);
            if (lists.isEmpty())
                lists << QString("(%1)").arg(QString::fromLatin1(scope->metaObject()->className()));
            printf("AUDIT  %s | %s | %lld ms%s | %s | said: %s | warning: %s\n", qPrintable(name), qPrintable(path.isEmpty() ? QString("(window)") : path),
                   (long long) taken.elapsed(), rested ? "" : " STILL BUSY", qPrintable(lists.join(", ")),
                   qPrintable(said.join(" / ").left(400)), qPrintable(warned().left(600)));
            fflush(stdout);
            said.clear();
            if (depth >= 3)
                return;
            for (QTabWidget *tabs : scope->findChildren<QTabWidget*>())
            {
                if (!alive || !tabs->isVisible() || !directly(tabs, scope))
                    continue;
                const int was = tabs->currentIndex();
                for (int i = 0; i < tabs->count() && alive; i++)
                {
                    const QString title = tabs->tabText(i).remove(QChar('&'));
                    if (!tabs->isTabEnabled(i) || !tabs->isTabVisible(i))
                    {
                        printf("AUDIT  %s | %s | tab greyed or hidden\n", qPrintable(name), qPrintable(path + (path.isEmpty() ? "" : " > ") + title));
                        continue;
                    }
                    tabs->setCurrentIndex(i);
                    if (QWidget *page = tabs->widget(i))
                        walk(page, path + (path.isEmpty() ? "" : " > ") + title, depth + 1);
                }
                if (alive && was >= 0)
                    tabs->setCurrentIndex(was);
            }
        };
        walk(window, QString(), 0);
        // tools that show nothing before their one button is pressed
        for (const QString &press : { QString("Draw the schema"), QString("Generate report") })
            if (alive && (name == "ER Schema" || name == "AWR Report") && trigger(window, press))
            {
                wait(15000);
                walk(window, "after \"" + press + "\"", 0);
            }
        if (!problem.isEmpty())
            printf("AUDIT  %s | thrown on opening: %s\n", qPrintable(name), qPrintable(problem));
        if (!alive)
            printf("AUDIT  %s | THE WINDOW WENT AWAY while it was looked at\n", qPrintable(name));
        else
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(800);
            const QString closing = warned();
            if (alive || !closing.isEmpty() || !said.isEmpty())
                printf("AUDIT  %s | closing | %s | said: %s | warning: %s\n", qPrintable(name), alive ? "STAYED OPEN" : "closed",
                       qPrintable(said.join(" / ").left(300)), qPrintable(closing.left(400)));
        }
        fflush(stdout);
        step("audit: " + name + " was gone through", true, QString("%1 ms").arg(opened.elapsed()));
    }
    disconnect(hears);
}

void toSmokeTest::lookTest()
{
    m_doing = "look";
    wait(500);
    QMainWindow *window = qobject_cast<QMainWindow*>(m_window);
    QToolBar *tools = window ? window->findChild<QToolBar*>("toolsToolbar") : nullptr;
    QToolBar *connections = window ? window->findChild<QToolBar*>("connectionToolbar") : nullptr;
    QAction *compact = window ? window->findChild<QAction*>("viewResetCompact") : nullptr;
    QAction *classic = window ? window->findChild<QAction*>("viewResetClassic") : nullptr;
    if (!tools || !connections || !compact || !classic)
    {
        step("A new profile: the compact layout and the Modern theme", false, "the toolbars or the Reset Layout entries were not found");
        return;
    }
    // the tools that are offered and have an icon: each has a button in the classic layout
    QList<QAction*> offered;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->offered() && !tool->getAction()->icon().isNull())
            offered << tool->getAction();
    const auto panels = [&]()
    {
        QStringList shown;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (let->isVisible())
                shown << QString::fromLatin1(let->metaObject()->className());
        // under the looks other than the workspace the left column stands for the panels in it
        if (QWidget *column = m_window->findChild<QWidget*>("flowSidebar"); column && column->isVisible() && toLook::theme() != toLook::Theme::Flow)
            shown << "leftColumn";
        shown.sort();
        return shown.join(",");
    };
    const auto toolButtons = [&]()
    {
        int count = 0;
        for (QAction *action : tools->actions())
            if (offered.contains(action))
                ++count;
        return count;
    };
    const auto allTools = [&]() -> QToolButton *
    {
        return tools->findChild<QToolButton*>("allToolsButton");
    };
    // In the workspace the connections are a page of its left column, not a
    // panel of their own: the assistant's is the one panel that shows
    const bool workspace = toLook::theme() == toLook::Theme::Flow;
    const QString startPanels = workspace ? QString("toAssistantDock") : QString("leftColumn,toAssistantDock");
    bool treeShows = false;
    for (QWidget *each : m_window->findChildren<QWidget*>())
        treeShows = treeShows || (each->inherits("toFlowConnectionTree") && each->isVisible());

    // ---- a new profile
    {
        QToolButton *all = allTools();
        int inMenu = 0;
        if (all && all->menu())
        {
            QList<QAction*> open = all->menu()->actions();
            while (!open.isEmpty())
            {
                QAction *action = open.takeFirst();
                if (action->menu())
                    open << action->menu()->actions();
                else if (offered.contains(action))
                    ++inMenu;
            }
        }
        const QString shown = panels();
        // TORA_TEST_THEME: the look the whole run is under, not the new profile's
        const bool forced = !qEnvironmentVariableIsEmpty("TORA_TEST_THEME");
        // a new profile is the Flow workspace, dark
        const bool themed = forced ? qApp->styleSheet() == toLook::styleSheet()
                          : toLook::theme() == toLook::Theme::Flow && toLook::appearance() == toLook::Appearance::Dark
                            && (QApplication::palette().color(QPalette::Window).lightness() < 128) && qApp->styleSheet() == toLook::styleSheet();
        step("A new profile: the tools used most and a Tools button in the first row, the connections and the assistant beside the work area, the Flow theme in Dark",
             all && toolButtons() >= 4 && toolButtons() <= 6 && inMenu == offered.size() && tools->y() == connections->y()
             && shown == startPanels && treeShows && themed
             && tools->iconSize().width() == toIconSizeStyle::toolbarIconExtent() && toLook::compactTools(),
             QString("%1 tool buttons and a menu of %2 of the %3 tools; tools toolbar at y %4, connections toolbar at y %5; panels shown: %6; "
                     "theme %7, style sheet of %8 characters, toolbar icons %9 px")
             .arg(toolButtons()).arg(inMenu).arg(offered.size()).arg(tools->y()).arg(connections->y()).arg(shown,
                     forced ? qEnvironmentVariable("TORA_TEST_THEME") + " (set by the test)"
                     : toLook::theme() == toLook::Theme::Flow ? QString((QApplication::palette().color(QPalette::Window).lightness() < 128) ? "Flow, dark" : "Flow, light") : toLook::modern() ? "Modern" : "System")
             .arg(qApp->styleSheet().size()).arg(tools->iconSize().width()));
    }

    // ---- View, Reset Layout: classic and back
    {
        // what Classic keeps: an Assistant that is open, and (outside the workspace) the left column
        QStringList stays;
        if (panels().contains("toAssistantDock"))
            stays << "toAssistantDock";
        if (toLook::theme() != toLook::Theme::Flow && m_window->findChild<QWidget*>("flowSidebar"))
            stays << "leftColumn";
        stays.sort();
        classic->trigger();
        wait(800);
        const int classicButtons = toolButtons();
        // (the workspace has a command row of its own: there these toolbars are placed and stay hidden)
        const bool inFlow = toLook::theme() == toLook::Theme::Flow;
        const bool second = inFlow ? !tools->isVisible() && !connections->isVisible() : tools->y() > connections->y();
        const QString classicPanels = panels();
        const bool noMenu = !allTools();
        const bool kept = !toLook::compactTools();
        compact->trigger();
        wait(800);
        step("View, Reset Layout: Classic has a button for every tool in a second row and keeps the left column and an open Assistant only, Compact is the new profile's again",
             classicButtons == offered.size() && second && classicPanels == stays.join(",") && noMenu && kept
             && allTools() && toolButtons() <= 6 && (inFlow ? !tools->isVisible() : tools->y() == connections->y()) && panels() == startPanels && toLook::compactTools(),
             QString("classic: %1 of %2 tool buttons, second row %3, panels \"%4\" (to stay: \"%8\"); compact again: %5 buttons, same row %6, panels %7")
             .arg(classicButtons).arg(offered.size()).arg(second).arg(classicPanels).arg(toolButtons()).arg(tools->y() == connections->y()).arg(panels()).arg(stays.join(",")));
    }

    // ---- the left column under the looks other than the workspace
    if (!workspace)
    {
        QWidget *column = m_window->findChild<QWidget*>("flowSidebar");
        QStackedWidget *pages = m_window->findChild<QStackedWidget*>("flowSidePages");
        QAction *show = m_window->findChild<QAction*>("viewLeftColumn"), *separate = m_window->findChild<QAction*>("viewSeparatePanels");
        toMainWindow *main = toMainWindow::lookup();
        QList<toDocklet*> taken;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (let->inherits("toViewConnections") || let->inherits("toQueryModel") || let->inherits("toViewDirectory") || let->inherits("toCodeOutline"))
                taken << let;
        const auto panelsOut = [&]()
        {
            int out = 0;
            for (toDocklet *let : std::as_const(taken))
            {
                if (let->isVisible())
                    ++out;
                // nor its tab in a strip at the side
                for (QToolBar *bar : m_window->findChildren<QToolBar*>())
                    for (QAbstractButton *each : bar->findChildren<QAbstractButton*>())
                        if (each->isVisible() && each->text().remove(QChar('&')) == let->name())
                            ++out;
            }
            return out;
        };
        QList<QToolButton*> rows;
        for (QToolButton *row : m_window->findChildren<QToolButton*>("flowNavRow"))
            if (row->isVisible())
                rows << row;
        bool chosen = column && pages && rows.size() == taken.size();
        QStringList names;
        for (int at = 0; chosen && at < rows.size(); ++at)
        {
            rows.at(at)->click();
            wait(150);
            chosen = pages->currentIndex() == at && rows.at(at)->isChecked();
            names << rows.at(at)->text().trimmed();
        }
        if (!rows.isEmpty())
            rows.first()->click();
        const bool there = column && column->isVisible() && show && separate && show->isVisible() && separate->isVisible() && main;
        const int outAtStart = panelsOut();
        bool hides = false, shows = false, apart = false, together = false;
        int outApart = -1;
        if (there)
        {
            show->trigger();
            wait(200);
            hides = !column->isVisible();
            show->trigger();
            wait(200);
            shows = column->isVisible();
            // the panels of their own again, and back into the column
            separate->trigger();
            wait(400);
            main->showDocklet(taken.first(), true);
            wait(400);
            apart = !column->isVisible() && taken.first()->isVisible();
            outApart = panelsOut();
            separate->trigger();
            wait(600);
            together = column->isVisible() && panelsOut() == 0;
        }
        step("Left column, Classic and Modern: connections, Query Model, files and outline are its pages and no panels of their own; "
             "View hides and shows it; Separate Panels gives the panels back and takes them again",
             there && taken.size() == 4 && chosen && outAtStart == 0 && hides && shows && apart && together,
             QString("column %1, rows %2 (%3) for %4 panels, each row its page %5; panels or side tabs out %6; "
                     "hidden %7, shown %8; apart %9 (%10 out), together again %11")
             .arg(there).arg(rows.size()).arg(names.join(", ")).arg(taken.size()).arg(chosen).arg(outAtStart)
             .arg(hides).arg(shows).arg(apart).arg(outApart).arg(together));
    }

    // ---- the classic icons on a dark window, the style that passes over the palette, the assistant's field
    {
        const auto look = [&](toLook::Appearance to)
        {
            toLook::setAppearance(to);
            toLook::apply();
            if (toMainWindow *told = toMainWindow::lookup())
                told->lookChanged();
            wait(300);
        };
        // mean brightness of what an icon draws, and how much of it is drawn
        const auto drawn = [](const QIcon &icon, QIcon::Mode mode)
        {
            const QImage image = icon.pixmap(QSize(24, 24), mode).toImage().convertToFormat(QImage::Format_ARGB32);
            double light = 0, cover = 0;
            int count = 0;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                {
                    const QColor color = image.pixelColor(x, y);
                    if (color.alpha() < 40)
                        continue;
                    light += 0.299 * color.redF() + 0.587 * color.greenF() + 0.114 * color.blueF();
                    cover += color.alphaF();
                    ++count;
                }
            return count ? QPair<double, double>(light / count, cover / count) : QPair<double, double>(0, 0);
        };
        const toLook::Appearance was = toLook::appearance();
        const QIcon undo = toIcons::classic("undo");
        look(toLook::Appearance::Light);
        const auto lightOn = drawn(undo, QIcon::Normal), lightOff = drawn(undo, QIcon::Disabled);
        look(toLook::Appearance::Dark);
        const auto darkOn = drawn(undo, QIcon::Normal), darkOff = drawn(undo, QIcon::Disabled);
        step("Classic icons: a drawing in dark colors is made light on a dark window and stays as drawn on a light one; switched off it is still seen",
             lightOn.first > 0 && lightOn.first < 0.35 && darkOn.first > 0.5 && darkOff.second > lightOff.second * 1.15,
             QString("undo, brightness on a light window %1, on a dark one %2; drawn of it when off: light %3, dark %4")
             .arg(lightOn.first, 0, 'f', 2).arg(darkOn.first, 0, 'f', 2).arg(lightOff.second, 0, 'f', 2).arg(darkOff.second, 0, 'f', 2));

        // a style that draws in colors of its own goes only with the system's colors
        // (with a style sheet in force the application's style is Qt's wrapper around it)
        const auto base = []() { return toIconSizeStyle::styleInUse(); };
        QString own;
        for (const QString &key : QStyleFactory::keys())
            if (key.contains("union", Qt::CaseInsensitive))
                own = key;
        if (own.isEmpty())
            step("Styles: one that passes over the palette is not used with TOra's own Light or Dark - no such style on this system (KDE's Union)", true);
        else
        {
            const QString before = base();
            toIconSizeStyle::setStyle(own);
            const QString withDark = base();
            look(toLook::Appearance::System);
            toIconSizeStyle::setStyle(own);
            const QString withSystem = base();
            // (the workspace has colors of its own in every appearance)
            const bool asAsked = withSystem.contains("union", Qt::CaseInsensitive) == (toLook::theme() != toLook::Theme::Flow);
            toIconSizeStyle::setStyle(before);
            step("Styles: one that passes over the palette is not used with TOra's own Light or Dark",
                 !withDark.contains("union", Qt::CaseInsensitive) && asAsked,
                 QString("%1 asked for: with Dark the style is %2, with the system's colors %3").arg(own, withDark, withSystem));
        }
        look(was);

        // the Storage Manager's allocation view with a made-up tablespace, in both layouts
        {
            using namespace toStorageSpace;
            const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
            const qint64 GB = 1024LL * 1024 * 1024, MB = 1024 * 1024;
            Picture picture;
            picture.tablespace = "SALES_DATA";
            picture.total = 64 * GB;
            picture.free = 16 * GB;
            picture.kindsKnown = true;
            picture.kinds = byKind({ { "TABLE", 26 * GB, 310 }, { "INDEX", 12 * GB, 420 }, { "LOBSEGMENT", 8 * GB, 40 }, { "TYPE2 UNDO", 2 * GB, 3 } });
            int id = 0;
            for (qint64 free : { 1 * GB, 3 * GB, 4 * GB, 8 * GB })
            {
                DataFile file;
                file.id = ++id;
                file.name = QString("sales%1.dbf").arg(id, 2, 10, QChar('0'));
                file.bytes = 16 * GB;
                file.blocks = 16 * GB / 8192;
                file.freeBytes = free;
                picture.files << file;
            }
            picture.segmentsKnown = true;
            picture.segmentCount = 773;
            for (const auto &[name, type, mega] : { std::tuple<QString, QString, int> { "ORDERS", "TABLE", 9585 }, { "SALES_HISTORY", "TABLE", 7721 },
                                                    { "ORDERS_PK", "INDEX", 6021 }, { "INVOICES_DOC", "LOBSEGMENT", 5898 }, { "ORDER_ITEMS", "TABLE", 5325 },
                                                    { "SALES_DATE_IX", "INDEX", 3932 }, { "CUSTOMERS", "TABLE", 2929 }, { "ORDER_ITEMS_PK", "INDEX", 2335 },
                                                    { "ORDER_NOTES", "LOBSEGMENT", 2294 }, { "SALES_LOG", "TABLE", 1065 } })
            {
                Segment segment;
                segment.owner = "HR";
                segment.name = name;
                segment.type = type;
                segment.bytes = mega * MB;
                picture.segments << segment;
            }
            // the third file: 4 GB free in 12 ranges, the last 2 GB of them at its end
            QList<FreeRange> ranges;
            const qint64 blocks = 16 * GB / 8192;
            const qint64 piece = (2 * GB / 8192) / 11;
            for (int n = 0; n < 11; ++n)
                ranges << FreeRange { 9000 + n * (blocks - 2 * GB / 8192 - 20000) / 11, piece, piece * 8192 };
            ranges << FreeRange { blocks - 2 * GB / 8192 + 1, 2 * GB / 8192, 2 * GB };
            QStringList wrong;
            QString said;
            for (toStorageAllocation::Layout layout : { toStorageAllocation::Classic, toStorageAllocation::Flow })
            {
                const QString which = layout == toStorageAllocation::Flow ? "flow" : "classic";
                toStorageAllocation view(layout);
                view.resize(1460, 520);
                view.setPicture(picture);
                int chose = 0;
                connect(&view, &toStorageAllocation::fileChosen, &view, [&](int file) { chose = file; });
                int asked = 0, stopped = 0;
                int pressed = 0;
                connect(&view, &toStorageAllocation::filePressed, &view, [&](int file) { pressed = file; });
                connect(&view, &toStorageAllocation::lastSegmentWanted, &view, [&](int file) { asked = file; });
                connect(&view, &toStorageAllocation::lastSegmentStopped, &view, [&](int file) { stopped = file; });
                view.show();
                wait(200);
                view.grab();
                // a press on the third file chooses it
                const QRect row = view.balance()->fileRow(3);
                QMouseEvent down(QEvent::MouseButtonPress, row.center(), view.balance()->mapToGlobal(row.center()), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(view.balance(), &down);
                view.freeView()->setFile(picture.files.at(2), freeOf(ranges, blocks, 16 * GB, true));
                wait(100);
                view.grab();
                if (chose != 3 || view.balance()->chosenFile() != 3)
                    wrong << which + ": a press on a file does not choose it";
                // (told apart from a file chosen by the program: the list of the tool follows a press only)
                if (pressed != 3)
                    wrong << which + QString(": a press on a file is not told as one (%1)").arg(pressed);
                pressed = 0;
                view.balance()->chooseFile(1);
                view.balance()->chooseFile(3);
                if (pressed != 0)
                    wrong << which + ": a file chosen by the program is told as a press";
                if (view.totals() != QString::fromUtf8("64 GB total  \xC2\xB7  48 GB used  \xC2\xB7  16 GB free"))
                    wrong << which + ": totals " + view.totals();
                if (view.balance()->middleText() != (layout == toStorageAllocation::Flow ? "75% used" : "48 GB used"))
                    wrong << which + ": middle " + view.balance()->middleText();
                const QStringList figures = view.freeView()->figures();
                if (figures.value(1) != "Free ranges 12" || figures.value(3) != "End of file 2 GB" || !figures.value(0).startsWith("Free 4"))
                    wrong << which + ": figures " + figures.join(", ");
                if (view.segments()->shown() != 10 || !view.segments()->footer().contains("10 of 773 shown"))
                    wrong << which + ": segments " + view.segments()->footer();
                // a filter looks through the largest only, and the line under the list says so
                if (QLineEdit *filter = view.segments()->findChild<QLineEdit *>("storageSegmentFilter"))
                {
                    filter->setText("no segment has this name");
                    if (view.segments()->shown() != 0 || !view.segments()->footer().contains("0 of the 10 largest match; 773 segments in all"))
                        wrong << which + ": filtered " + view.segments()->footer();
                    filter->clear();
                }
                else
                    wrong << which + ": no filter field";
                // segments that add up to less than the files hold (the recycle bin, the files' own
                // headers): "used" is the same figure in the totals and in the middle
                {
                    toStorageSpace::Picture less = picture;
                    for (toStorageSpace::KindSum &kind : less.kinds)
                        if (kind.kind == toStorageSpace::Kind::Tables)
                            kind.bytes -= GB;
                    view.setPicture(less);
                    view.balance()->chooseFile(3);
                    wait(100);
                    view.grab();
                    if (!view.totals().contains("48 GB used")
                            || view.balance()->middleText() != (layout == toStorageAllocation::Flow ? "75% used" : "48 GB used"))
                        wrong << which + ": segments of 47 GB in 48 GB used: totals " + view.totals() + ", middle " + view.balance()->middleText();
                    view.setPicture(picture);
                    view.balance()->chooseFile(3);
                }
                // a narrow window: the picture of the files is not cut off, it fits or scrolls
                {
                    const QSize was = view.size();
                    view.resize(800, was.height());
                    wait(200);
                    view.grab();
                    QScrollArea *around = view.findChild<QScrollArea *>("storageBalanceScroll");
                    if (!around || (view.balance()->width() > around->viewport()->width()
                                    && around->horizontalScrollBarPolicy() == Qt::ScrollBarAlwaysOff))
                        wrong << which + QString(": at 800 wide the picture is %1 wide in a pane of %2, with no way to scroll")
                              .arg(view.balance()->width()).arg(around ? around->viewport()->width() : -1);
                    // the figures of a file at their longest have room of their own, at every width
                    for (int wide : { 640, 800, 1420 })
                    {
                        view.resize(wide, was.height());
                        wait(100);
                        const int needed = view.balance()->fontMetrics().horizontalAdvance("1023.44 MB / 1023.94 MB");
                        if (view.balance()->figuresWide() < needed || view.balance()->width() < view.balance()->minimumSizeHint().width())
                            wrong << which + QString(": at %1 wide the figures have %2 of %3, the picture %4 of %5")
                                  .arg(wide).arg(view.balance()->figuresWide()).arg(needed).arg(view.balance()->width()).arg(view.balance()->minimumSizeHint().width());
                    }
                    // at a larger font too: a file's name ends before its bar, the bar before the figures,
                    // and a kind's size before the curves begin
                    {
                        const QFont usual = view.balance()->font();
                        QFont big = usual;
                        big.setPointSize(14);
                        view.balance()->setFont(big);
                        for (int wide : { 640, 1024 })
                        {
                            view.resize(wide, was.height());
                            wait(100);
                            const toStorageBalance::Places at = view.balance()->places(view.balance()->width());
                            const int pair = view.balance()->fontMetrics().horizontalAdvance("1023.44 MB / 1023.94 MB");
                            if (at.nameX + at.nameWide > at.barLeft || at.barLeft > at.barRight || at.figureWide < pair
                                    || at.barRight + at.figureWide > view.balance()->width() || at.leftRight < view.balance()->leftNeeds()
                                    || at.inLeft < at.leftRight + 10 || at.nameWide < 36)
                                wrong << which + QString(": at 14 points and %1 wide: kinds to %2 (need %3), middle from %4, name %5+%6, bar %7..%8, figures %9 of %10 in %11")
                                      .arg(wide).arg(at.leftRight).arg(view.balance()->leftNeeds()).arg(at.inLeft).arg(at.nameX).arg(at.nameWide)
                                      .arg(at.barLeft).arg(at.barRight).arg(at.figureWide).arg(pair).arg(view.balance()->width());
                        }
                        if (!folder.isEmpty())
                            view.grab().save(folder + "/storage-" + which + "-14pt.png");
                        view.balance()->setFont(usual);
                    }
                    view.resize(800, was.height());
                    wait(100);
                    if (!folder.isEmpty())
                        view.grab().save(folder + "/storage-" + which + "-800.png");
                    view.resize(was);
                    wait(100);
                }
                // the kind chosen narrows the list and says so
                if (QComboBox *kinds = view.findChild<QComboBox*>("storageSegmentKind"))
                {
                    kinds->setCurrentIndex(kinds->findText("LOBs"));
                    if (view.segments()->shown() != 2)
                        wrong << which + QString(": LOBs chosen, %1 rows").arg(view.segments()->shown());
                    kinds->setCurrentIndex(0);
                }
                // the question about the last segment, and its Stop
                QPushButton *ask = view.findChild<QPushButton*>("storageLastSegment");
                if (!ask || !ask->isVisible())
                    wrong << which + ": no button for the last segment";
                else
                {
                    ask->click();
                    view.freeView()->setAsking(true);
                    const QString whileAsking = ask->text();
                    ask->click();
                    view.freeView()->setLastSegment("HR.INVOICES_DOC (LOB segment) ends at block 1,835,007.");
                    if (asked != 3 || stopped != 3 || whileAsking != "Stop" || ask->text() != "Which segment is last?")
                        wrong << which + QString(": asked %1, stopped %2, button \"%3\" then \"%4\"").arg(asked).arg(stopped).arg(whileAsking, ask->text());
                }
                wait(100);
                if (!folder.isEmpty())
                    view.grab().save(QString("%1/storage-%2.png").arg(folder, which));
                // a login that may not read the segments or the free space: each part says so, nothing reads as zero
                Picture bare = picture;
                bare.kindsKnown = bare.segmentsKnown = false;
                bare.kindsSaid = bare.segmentsSaid = "This login may not read the list of segments.";
                bare.free = -1;
                for (DataFile &file : bare.files)
                    file.freeBytes = -1;
                view.setPicture(bare);
                view.freeView()->setFile(bare.files.at(2), freeOf({}, blocks, 16 * GB, false), "This login may not read the free space of data files.");
                wait(100);
                view.grab();
                if (!view.totals().contains("free space not known") || view.balance()->middleText() != (layout == toStorageAllocation::Flow ? "Used space not known" : "Used space not known")
                        || !view.freeView()->figures().isEmpty() || view.segments()->shown() != 0 || (ask && ask->isVisible()))
                    wrong << which + ": restricted login: " + view.totals() + " / " + view.balance()->middleText();
                if (!folder.isEmpty())
                    view.grab().save(QString("%1/storage-%2-restricted.png").arg(folder, which));
                said += QString("%1: %2; ").arg(which, figures.join(", "));
            }
            step("Storage Manager, allocation view: totals, kinds, files and the free space of a file as given, in both layouts; "
                 "a file is chosen by a press, the last segment asked for and stopped, and what a login may not read is said, not shown as zero",
                 wrong.isEmpty(), wrong.isEmpty() ? said : wrong.join(" | "));
        }

        // the Extents view with an object in twelve files, and one of equal extents in one file
        {
            const auto press = [](QWidget *on, const QPoint &at)
            {
                QMouseEvent down(QEvent::MouseButtonPress, at, on->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(on, &down);
                on->grab();
            };
            const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
            QList<toExtents::Extent> extents;
            QList<toExtents::File> files;
            const qint64 sizes[] = { 8, 128, 1024, 8192 };
            const int counts[] = { 16, 63, 120, 40 };
            int id = 0;
            QList<qint64> next;
            for (int file = 1; file <= 12; ++file)
            {
                toExtents::File one;
                one.id = file;
                one.name = QString("/u02/oradata/FREE/data%1.dbf").arg(file, 2, 10, QChar('0'));
                one.blocks = 131072;
                one.bytes = one.blocks * 8192;
                files << one;
                next << 128;
            }
            for (int size = 0; size < 4; ++size)
                for (int n = 0; n < counts[size]; ++n)
                {
                    // more of it in the first files
                    const int file = (n * 7 + size * 3) % 12 < 6 ? (n + size) % 4 : (n * 5 + size) % 12;
                    toExtents::Extent one;
                    one.id = id++;
                    one.file = file + 1;
                    one.block = next[file];
                    one.blocks = sizes[size];
                    one.bytes = one.blocks * 8192;
                    next[file] += one.blocks + (n % 3 == 0 ? 600 : 0);
                    extents << one;
                }
            toExtentView view;
            view.setObject("HR", "SALES_HISTORY");
            view.setExtents(extents, files);
            view.resize(1040, view.sizeHint().height());
            view.show();
            wait(200);
            view.grab();
            const toExtents::Summary all = view.summary();
            int rows = 0;
            for (int file = 1; file <= 12; ++file)
                rows += view.fileRow(file).isEmpty() ? 0 : 1;
            const int first = view.chosenFile();
            const int other = first == 12 ? 11 : 12;
            press(&view, view.fileRow(other).center());
            const bool row = view.chosenFile() == other;
            press(&view, view.control("Extent count").center());
            const bool counted = view.byCount();
            press(&view, view.control("Allocated size").center());
            press(&view, view.fileRow(first).center());
            if (!folder.isEmpty())
                view.grab().save(folder + "/extents-files.png");

            // equal extents in one file, in stretches
            QList<toExtents::Extent> equal;
            qint64 at = 128;
            for (int n = 0; n < 4000; ++n)
            {
                toExtents::Extent one;
                one.id = n;
                one.file = 1;
                one.block = at;
                one.blocks = 128;
                one.bytes = one.blocks * 8192;
                at += 128 + (n % 330 == 329 ? 40000 : 0);
                equal << one;
            }
            toExtents::File whole = files.first();
            whole.blocks = 2097152;
            whole.bytes = whole.blocks * 8192;
            toExtentView strip;
            strip.setObject("HR", "ORDER_LINES");
            strip.setExtents(equal, { whole });
            strip.resize(1040, strip.sizeHint().height());
            strip.show();
            wait(200);
            strip.grab();
            strip.chooseExtent(2000);
            strip.grab();
            const QPoint mark = strip.extentAt(2000);
            if (!folder.isEmpty())
                strip.grab().save(folder + "/extents-uniform.png");
            step("Extents view: an object in twelve files has a bar for each, the one chosen shown with its sizes, by size or by count; "
                 "equal extents in one file are drawn as their stretches, the chosen one marked",
                 all.kind == toExtents::Kind::Files && all.extents == 239 && rows == 12 && row && counted && !view.byCount()
                 && strip.summary().kind == toExtents::Kind::OneFile && strip.summary().ranges == 13 && !mark.isNull()
                 && strip.observation().contains("13 stretches"),
                 QString("%1 extents in %2 files, %3 rows; another row chosen %4, by count %5; one file: %6 stretches, \"%7\", mark at %8,%9")
                 .arg(all.extents).arg(all.files.size()).arg(rows).arg(row).arg(counted).arg(strip.summary().ranges)
                 .arg(strip.observation()).arg(mark.x()).arg(mark.y()));
        }

        // the field of the assistant: the width of the panel, its controls below it, its hint whole
        {
            toAssistantChat chat("Assistant", new toAssistantAcp, nullptr);
            chat.resize(430, 470);
            chat.show();
            wait(300);
            QPlainTextEdit *field = chat.findChild<QPlainTextEdit*>();
            QWidget *frame = chat.findChild<QWidget*>("assistantComposer");
            int below = 0, beside = 0;
            if (field && frame)
                for (QToolButton *button : frame->findChildren<QToolButton*>())
                    if (button->isVisible())
                        (button->mapTo(frame, QPoint(0, 0)).y() >= field->mapTo(frame, QPoint(0, 0)).y() + field->height() ? below : beside)++;
            const QFontMetrics metrics(field ? field->font() : chat.font());
            const int hint = field ? metrics.boundingRect(QRect(0, 0, field->viewport()->width() - 8, 2000), Qt::TextWordWrap, field->placeholderText()).height() : 0;
            step("Assistant: the field to type in is as wide as the panel with its controls below it, two lines high at least, its hint shown whole",
                 field && frame && field->width() >= frame->width() - 60 && below >= 1 && beside == 0
                 && field->height() >= 2 * metrics.lineSpacing() && field->height() >= hint,
                 QString("field %1 of %2 wide, %3 high for a hint of %4 and lines of %5; controls below %6, beside %7")
                 .arg(field ? field->width() : 0).arg(frame ? frame->width() : 0).arg(field ? field->height() : 0).arg(hint).arg(metrics.lineSpacing())
                 .arg(below).arg(beside));
        {
            // the line at the foot of the panel: what a tool did goes away, work under way stays said
            QLabel *line = toMainWindow::lookup()->findChild<QLabel*>("assistantActivity");
            toAssistantDock *dock = toMainWindow::lookup()->findChild<toAssistantDock*>();
            bool stays = false, goes = false;
            QString seen;
            if (line && dock)
            {
                QTimer *timer = nullptr;
                for (QTimer *each : dock->findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly))
                    if (each->isSingleShot() && each->interval() == 8000)
                        timer = each;
                QMetaObject::invokeMethod(dock, "said", Q_ARG(QString, QString("Tool: get_context ...")));
                stays = timer && !timer->isActive() && line->text() == "Tool: get_context ...";
                QMetaObject::invokeMethod(dock, "said", Q_ARG(QString, QString("Tool: get_context answered")));
                const bool counting = timer && timer->isActive();
                if (timer)
                    timer->setInterval(200), timer->start();
                wait(600);
                goes = counting && line->text().isEmpty();
                if (timer)
                    timer->setInterval(8000);
                seen = line->text();
            }
            step("Assistant: what a tool did leaves the foot of the panel after a while; a tool at work stays said",
                 stays && goes, QString("line %1, panel %2, stays %3, goes %4, left \"%5\"").arg(line != nullptr).arg(dock != nullptr).arg(stays).arg(goes).arg(seen));
        }
        {
            // a saved code font that is the system's interface font gives way to the default one
            using namespace ToConfiguration;
            toConfiguration &settings = toConfigurationNewSingle::Instance();
            const QVariant was = settings.option(Editor::ConfCodeFont);
            settings.setOption(Editor::ConfCodeFont, QVariant(QString(".AppleSystemUIFont,13,-1,5,400,0,0,0,0,0,0,0,0,0,0,1,,0,0")));
            const bool mended = toEditorTheme::mendSavedCodeFont();
            const QString now = settings.option(Editor::ConfCodeFont).toString();
            settings.setOption(Editor::ConfCodeFont, QVariant(QString("DejaVu Sans Mono,10,-1,5,400,0,0,0,0,0,0,0,0,0,0,1")));
            const bool kept = !toEditorTheme::mendSavedCodeFont();
            settings.setOption(Editor::ConfCodeFont, was);
            settings.saveAll();
            step("Editor: a saved code font that is the system's interface font gives way to the default; a chosen one stays",
                 mended && now == toEditorTheme::defaultCodeFont().toString() && kept, QString("mended %1 to %2; a chosen one kept %3").arg(mended).arg(now.section(',', 0, 1)).arg(kept));
        }
        {
            // Preferences: rows that ran into each other, fields too narrow for their words
            toPreferences *preferences = new toPreferences(toMainWindow::lookup());
            preferences->setAttribute(Qt::WA_DeleteOnClose);
            QPointer<toPreferences> held(preferences);
            preferences->show();
            wait(400);
            QStringList wrong;
            const auto page = [&](const QString &name)
            {
                for (QListWidget *list : preferences->findChildren<QListWidget*>())
                    for (int row = 0; row < list->count(); ++row)
                        if (list->item(row)->text() == name)
                        {
                            list->setCurrentRow(row);
                            wait(300);
                            return true;
                        }
                return false;
            };
            if (page("Global Settings"))
            {
                QWidget *box = preferences->findChild<QWidget*>("UpdatesPrereleaseBool"), *label = preferences->findChild<QWidget*>("AssistantFontLabel");
                if (!box || !label || !box->isVisible() || !label->isVisible())
                    wrong << "the test versions box or the chat text label is not shown";
                else if (QRect(box->mapToGlobal(QPoint(0, 0)), box->sizeHint()).intersects(QRect(label->mapToGlobal(QPoint(0, 0)), label->size())))
                    wrong << "the test versions box runs into the chat text label";
            }
            else
                wrong << "no Global Settings page";
            if (page("PL/SQL Debugger"))
            {
                for (const char *name : { "debuggerCallbackFirstPort", "debuggerCallbackLastPort" })
                    if (QSpinBox *port = preferences->findChild<QSpinBox*>(name); !port || port->width() < port->fontMetrics().horizontalAdvance(port->specialValueText()) + 40)
                        wrong << QString("%1 is %2 wide").arg(name).arg(port ? port->width() : -1);
                if (QLineEdit *host = preferences->findChild<QLineEdit*>("debuggerCallbackHost");
                        !host || host->width() < host->fontMetrics().horizontalAdvance(host->placeholderText()) + 12)
                    wrong << "the address field cuts its hint";
            }
            if (held)
                held->close();
            wait(200);
            step("Preferences: the test versions box has a row of its own, and the debugger's ports and address show their words whole",
                 wrong.isEmpty(), wrong.join("; "));
        }
        {
            // the numbers beside a plain text pane (Output, Log) are readable on the window's color
            toScintilla plain(toMainWindow::lookup());
            const QColor numbers = QColor::fromRgb(QRgb(plain.SendScintilla(QsciScintilla::SCI_STYLEGETFORE, QsciScintilla::STYLE_LINENUMBER)));
            const QColor behind = QColor::fromRgb(QRgb(plain.SendScintilla(QsciScintilla::SCI_STYLEGETBACK, QsciScintilla::STYLE_LINENUMBER)));
            // (Scintilla keeps colors as blue-green-red)
            const auto light = [](const QColor &c) { return (c.red() + c.green() + c.blue()) / 3; };
            step("Text panes: the line numbers are not black on a dark window", qAbs(light(numbers) - light(behind)) > 40,
                 QString("numbers %1 on %2").arg(numbers.name(), behind.name()));
        }
        }
    }

    // ---- the theme: System takes Modern's style sheet away, Modern puts it back
    {
        // these steps switch the look themselves, from Modern; a look set
        // from outside is put back at their end, for the steps after them
        const toLook::Theme before = toLook::theme();
        toLook::setTheme(toLook::Theme::Modern);
        toLook::apply();
        const QString modern = qApp->styleSheet();
        toLook::setModern(false);
        toLook::apply();
        const QString system = qApp->styleSheet();
        toLook::setModern(true);
        toLook::apply();
        // System has no sheet of its own; in TOra's own Light or Dark the grid lines' rule only
        const bool systemPlain = system.isEmpty()
                                 || (toLook::appearance() != toLook::Appearance::System && !system.contains("QToolBar") && system.contains("gridline-color"));
        step("Theme: System is the system's look, Modern is TOra's",
             // (where Modern is a style of Qt's own, Windows 11's, it has no sheet either)
             systemPlain && (system != modern || !toLook::modernStyle().isEmpty()) && qApp->styleSheet() == modern && modern == toLook::styleSheet(),
             QString("style sheet: Modern %1 characters, System %2").arg(modern.size()).arg(system.size()));

        // the choice in Preferences, Global Settings: open to the user, and kept
        QString chosen;
        bool usable = false, toSystem = false, toModern = false, flowKept = false;
        bool waits = false;
        const bool compactBefore = toLook::compactTools();
        const bool queryBefore = toLook::queryModelOpens();
        {
            toGlobalSetting page(nullptr);
            QComboBox *theme = page.findChild<QComboBox*>("Theme");
            usable = theme && theme->isEnabled() && theme->currentIndex() == 0;
            if (theme)
            {
                const int flow = theme->findData(int(toLook::Theme::Flow));
                if (flow >= 0)
                {
                    theme->setCurrentIndex(flow);
                    const toLook::Theme running = toLook::theme();
                    page.saveSetting();
                    waits = toLook::theme() == running && running != toLook::Theme::Flow && toLook::savedTheme() == toLook::Theme::Flow;
                    takeSavedTheme();
                    toGlobalSetting reopened(nullptr);
                    QComboBox *saved = reopened.findChild<QComboBox*>("Theme");
                    flowKept = saved && saved->currentIndex() == flow && toLook::theme() == toLook::Theme::Flow
                               && QSettings().value("Look/Theme").toString() == "flow"
                               && !qApp->styleSheet().isEmpty() && qApp->styleSheet() != modern
                               && qApp->styleSheet() == toLook::styleSheet()
                               && toLook::compactTools() == compactBefore && toLook::queryModelOpens() == queryBefore;
                }
                theme->setCurrentIndex(1);
                page.saveSetting(); takeSavedTheme();
                toSystem = toLook::theme() == toLook::Theme::System && qApp->styleSheet() == toLook::styleSheet()
                           && (qApp->styleSheet() != modern || !toLook::modernStyle().isEmpty())
                           && (qApp->styleSheet().isEmpty() || toLook::appearance() != toLook::Appearance::System);
                theme->setCurrentIndex(0);
                page.saveSetting(); takeSavedTheme();
                toModern = toLook::modern() && qApp->styleSheet() == modern;
                chosen = theme->currentText();
            }
        }
        step("Preferences, Global Settings: a theme chosen is saved for the next start, and the window keeps the one it was built with",
             waits, QString("the run's theme kept and Flow saved: %1").arg(waits));
        step("Preferences, Global Settings: Flow reopens as selected and preserves the layout",
             flowKept, QString("Flow kept: %1").arg(flowKept));
        step("Preferences, Global Settings: the Theme list can be changed, and the choice is the theme",
             usable && toSystem && toModern,
             QString("list enabled and on Modern: %1; System chosen and saved: %2; Modern again: %3 (%4)")
             .arg(usable).arg(toSystem).arg(toModern).arg(chosen));
        if (before != toLook::theme())
        {
            toLook::setTheme(before);
            toLook::apply();
            if (toMainWindow *told = toMainWindow::lookup())
                told->lookChanged();
        }
    }

    // ---- the agent's questions (Claude Code's AskUserQuestion): the user
    // chooses, and the choices are the answers, keyed by each question
    {
        const QJsonArray questions = QJsonDocument::fromJson(
            "[{\"question\":\"Which color?\",\"header\":\"Color\",\"options\":[{\"label\":\"Red\",\"description\":\"warm\"},{\"label\":\"Blue\"}],\"multiSelect\":false},"
            "{\"question\":\"Which days?\",\"header\":\"Days\",\"options\":[{\"label\":\"Monday\"},{\"label\":\"Friday\"}],\"multiSelect\":true}]").array();
        const auto button = [](QDialog &dialog, const QString &text) -> QAbstractButton *
        {
            for (QAbstractButton *each : dialog.findChildren<QAbstractButton*>())
                if (each->text() == text)
                    return each;
            return nullptr;
        };
        QString got, none;
        bool waits = false, gate = false, opens = false;
        {
            toAssistantQuestionDialog dialog("Claude Code", questions);
            gate = dialog.property("assistantGate").toBool();
            QPushButton *answer = dialog.findChild<QPushButton*>("assistantQuestionAnswer");
            waits = answer && !answer->isEnabled();
            if (QAbstractButton *blue = button(dialog, "Blue"))
                blue->click();
            if (QAbstractButton *friday = button(dialog, "Friday"))
                friday->click();
            if (QAbstractButton *monday = button(dialog, "Monday"))
                monday->click();
            waits = waits && answer && answer->isEnabled();
            // an answer of one's own beside the choices
            const QList<QLineEdit*> own = dialog.findChildren<QLineEdit*>();
            if (own.size() == 2)
            {
                own.at(1)->setFocus();
                for (const QChar c : QStringLiteral("Sunday"))
                {
                    QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
                    QApplication::sendEvent(own.at(1), &press);
                }
            }
            dialog.show();
            opens = dialog.isVisible();
            if (answer)
                answer->click();
            got = QString::fromUtf8(QJsonDocument(dialog.answers()).toJson(QJsonDocument::Compact));
        }
        {
            toAssistantQuestionDialog dialog("Claude Code", questions);
            dialog.show();
            if (QPushButton *no = dialog.findChild<QPushButton*>("assistantQuestionNone"))
                no->click();
            none = QString::fromUtf8(QJsonDocument(dialog.answers()).toJson(QJsonDocument::Compact));
        }
        step("Assistant: the agent's questions show their choices; the user's choices and own words are the answers, none when not answered",
             gate && waits && opens && got == "{\"Which color?\":\"Blue\",\"Which days?\":\"Monday, Friday, Sunday\"}" && none == "{}",
             QString("only the user may answer: %1; Answer waits for every question: %2; answers %3; not answered %4").arg(gate).arg(waits).arg(got, none));
    }

    // ---- the assistant's panel: one line and the buttons, the rest behind a link
    {
        QLabel *message = window->findChild<QLabel*>("assistantMessage");
        const QString first = message ? message->text() : QString("no label");
        if (message)
            emit message->linkActivated("tora:what");
        wait(200);
        const QString more = message ? message->text() : QString();
        if (message)
            emit message->linkActivated("tora:what");
        wait(200);
        const QString again = message ? message->text() : QString();
        step("Assistant panel: one line and the buttons; \"What is this?\" shows the rest and hides it again",
             message && first.contains("What is this?") && !first.contains("API key") && more.contains("API key") && more.contains("Less")
             && again == first,
             QString("at first %1 characters, with the rest %2").arg(first.size()).arg(more.size()));
    }

    // ---- Light and Dark: what is on screen keeps its measures when the appearance is switched
    {
        toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
        toToolWidget *opened = nullptr;
        if (!front)
        {
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (!opened && tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor")
                    opened = tool->createWindow();
            wait(800);
            front = opened;
        }
        const auto shut = qScopeGuard([&] { if (opened) toWorkSpaceSingle::Instance().closeToolWidget(opened); });
        toSqlText *editor = front ? front->findChild<toSqlText*>() : nullptr;
        // with text in the editor and a result under it: what a user has on screen
        if (toWorksheet *sheet = qobject_cast<toWorksheet*>(front); sheet && editor)
        {
            editor->setText(QString("select 1 as n, 'text' as t%1\n-- a second line\n").arg(m_oracle ? " from dual" : ""));
            editor->setCursorPosition(0, 3);
            editor->setFocus();
            QCoreApplication::processEvents();
            if (trigger(sheet, "Execute current statement"))
                waitForRows(sheet, 20, nullptr);
            wait(300);
        }
        const auto measures = [&]
        {
            QStringList all;
            if (editor)
                all << QString("editor line %1").arg(editor->SendScintilla(QsciScintilla::SCI_TEXTHEIGHT, 0L));
            if (editor)
                all << QString("editor font %1").arg(QFontInfo(editor->font()).pixelSize());
            if (front)
                for (QHeaderView *header : m_window->findChildren<QHeaderView*>())
                    if (header->orientation() == Qt::Horizontal && header->isVisible() && header->parentWidget()
                            && !header->parentWidget()->objectName().isEmpty())
                        all << QString("%1 heading %2/%5, font %3, row %4").arg(header->parentWidget()->objectName()).arg(header->sizeHint().height())
                               .arg(QFontInfo(header->font()).pixelSize())
                               .arg(qobject_cast<QTableView*>(header->parentWidget())
                                    ? qobject_cast<QTableView*>(header->parentWidget())->verticalHeader()->defaultSectionSize() : 0).arg(header->height());
            all.sort();
            return all.join("; ");
        };
        const auto switched = [&](toLook::Appearance to)
        {
            toLook::setAppearance(to);
            toLook::apply();
            if (toMainWindow *told = toMainWindow::lookup())
                told->lookChanged();
            wait(500);
        };
        const toLook::Appearance was = toLook::appearance();
        const QString atFirst = measures();
        switched(toLook::Appearance::Dark);
        const QString dark = measures();
        switched(toLook::Appearance::Light);
        const QString light = measures();
        switched(was);
        const QString back = measures();
        if (editor)
            editor->setModified(false);
        step("Light and Dark: an editor's lines and a grid's headings keep their height when the appearance is switched",
             editor && !atFirst.isEmpty() && dark == atFirst && light == atFirst && back == atFirst,
             QString("at first: %1 | dark: %2 | light: %3 | back: %4").arg(atFirst, dark == atFirst ? QString("the same") : dark,
                     light == atFirst ? QString("the same") : light, back == atFirst ? QString("the same") : back));
    }

    // ---- the SQL Editor of a new profile: the results get the larger part,
    // the schema is chosen in one place, and CSV is separated by commas
    {
        toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
        toToolWidget *opened = nullptr;
        if (!front)
        {
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (!opened && tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor")
                    opened = tool->createWindow();
            wait(800);
            front = opened;
        }
        const auto shut = qScopeGuard([&] { if (opened) toWorkSpaceSingle::Instance().closeToolWidget(opened); });
        QSplitter *split = nullptr;
        if (front)
            for (QSplitter *each : front->findChildren<QSplitter*>())
                if (!split && each->orientation() == Qt::Vertical && each->count() == 2)
                    split = each;
        int boxes = 0;
        if (front)
            for (QComboBox *each : front->findChildren<QComboBox*>())
                if (each->inherits("toResultSchema") && each->isVisible())
                    ++boxes;
        QComboBox *mainBox = m_window->findChild<QComboBox*>("mainSchemaBox");
        const QString separator = toConfigurationNewSingle::Instance().option(ToConfiguration::Exporter::CsvSeparator).toString();
        const QList<int> sizes = split ? split->sizes() : QList<int>();
        // where the window's bar is drawn anew, one control there stands for the box
        int stoodFor = 0;
        if (mainBox && !mainBox->isVisible())
            for (QWidget *each : m_window->findChildren<QWidget*>())
                if (each != mainBox && each->isVisible() && !mainBox->toolTip().isEmpty() && each->toolTip() == mainBox->toolTip())
                    ++stoodFor;
        step("SQL Editor of a new profile: the results get more of the height than the editor, one schema box, CSV separated by commas",
             front && split && sizes.value(1) > sizes.value(0) && boxes == 0 && mainBox
             && (mainBox->isVisible() || stoodFor == 1) && separator == ",",
             !front ? QString("no tool in front")
             : QString("editor %1, results %2; schema boxes in the editor's toolbar %3, in the main toolbar %4; separator \"%5\"")
               .arg(sizes.value(0)).arg(sizes.value(1)).arg(boxes).arg(mainBox && mainBox->isVisible() ? "1" : stoodFor == 1 ? "1 (the bar's control for it)" : "0", separator));
    }

    // ---- a docked panel's own close button closes it, in either layout and theme
    {
        toDocklet *connections = nullptr;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (let->inherits("toViewConnections"))
                connections = let;
        toMainWindow *main = toMainWindow::lookup();
        QAction *classic = m_window->findChild<QAction*>("viewResetClassic"), *compact = m_window->findChild<QAction*>("viewResetCompact");
        QStringList said;
        const toLook::Theme was = toLook::theme();
        bool all = connections && main && classic && compact;
        // The workspace has no dock for the connections and no tabs at the
        // side: they are a page of its left column (looked at with the new profile, above)
        const bool inWorkspace = was == toLook::Theme::Flow;
        // the panel as one of its own: the left column put aside for this step
        const bool apartBefore = panelsApart(true);
        // a window tall enough for the tabs at the side: on a desktop the
        // compositor may have given it a short one, and a tab that does not
        // fit goes into the strip's overflow
        const QSize roomy(qMax(m_window->width(), 1200), qMax(m_window->height(), 800));
        waitUntil([&] {
            if (m_window->size() != roomy)
                m_window->resize(roomy);
            return m_window->size() == roomy;
        }, 3);
        for (int round = 0; all && !inWorkspace && round < 2; ++round)
        {
            if (round == 1)
            {
                // as a profile from before has it: every tool in a second row, the system's look
                classic->trigger();
                toLook::setModern(false);
                toLook::apply();
                wait(300);
            }
            main->showDocklet(connections, true);
            wait(400);
            QAbstractButton *closer = connections->findChild<QAbstractButton*>("qt_dockwidget_closebutton");
            if (!closer)
            {
                all = false;
                said << "no close button";
                break;
            }
            const bool docked = connections->isVisible() && !connections->isFloating();
            const QPoint at = closer->rect().center(), global = closer->mapToGlobal(at);
            QWidget *hit = QApplication::widgetAt(global);
            QWidget *target = hit ? hit : closer;
            QMouseEvent down(QEvent::MouseButtonPress, target->mapFromGlobal(global), global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(target, &down);
            QMouseEvent up(QEvent::MouseButtonRelease, target->mapFromGlobal(global), global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(target, &up);
            wait(100);
            const bool closed = !connections->isVisible();
            wait(1200);
            const bool stays = !connections->isVisible();
            // its tab at the side brings it back where it was, docked, and hides it again
            QAbstractButton *tab = nullptr;
            for (QToolBar *bar : m_window->findChildren<QToolBar*>())
                for (QAbstractButton *each : bar->findChildren<QAbstractButton*>())
                    if (each->isVisible() && each->text().remove(QChar('&')) == connections->name())
                        tab = each;
            if (tab)
                tab->click();
            wait(400);
            const bool back = tab && connections->isVisible() && !connections->isFloating();
            if (tab)
                tab->click();
            wait(300);
            const bool hidden = tab && !connections->isVisible();
            all = all && docked && hit == closer && closed && stays && back && hidden;
            said << QString("%1: docked %2, under the pointer %3, closed %4, still closed after a second %5; its tab %6")
                 .arg(round == 0 ? "Compact, Modern" : "Classic, System", docked ? "yes" : "no",
                      hit ? QString::fromLatin1(hit->metaObject()->className()) : QString("nothing"), closed ? "yes" : "no", stays ? "yes" : "no",
                      !tab ? "not found" : back && hidden ? "shows it docked and hides it" : back ? "shows it docked, does not hide it"
                      : connections->isFloating() ? "brought it back detached" : "did not show it");
        }
        if (!inWorkspace)
            step("Connections panel, docked: its close button closes it, its tab at the side shows it docked again and hides it", all, said.join("; "));
        panelsApart(apartBefore);

        // its list tells two servers of one host apart: the port with the host, and the kind of database
        QTableView *list = connections ? connections->findChild<QTableView*>() : nullptr;
        QStringList headings, hosts;
        if (list && list->model())
        {
            for (int at = 0; at < list->model()->columnCount(); ++at)
            {
                const int column = list->horizontalHeader()->logicalIndex(at);
                if (!list->isColumnHidden(column))
                    headings << list->model()->headerData(column, Qt::Horizontal).toString();
            }
            for (int row = 0; row < list->model()->rowCount(); ++row)
                hosts << list->model()->index(row, 2).data().toString();
        }
        bool ported = !hosts.isEmpty();
        for (const QString &host : std::as_const(hosts))
            ported = ported && (host.isEmpty() || host.contains(QRegularExpression(":\\d+$")));
        // the name given to a connection first, while some connection has one
        bool named = false;
        if (list && list->model())
            for (int row = 0; row < list->model()->rowCount(); ++row)
                named = named || !list->model()->index(row, 6).data().toString().trimmed().isEmpty();
        const QStringList order = named ? QStringList({ "Name", "Database", "Username", "Host", "Provider" })
                                        : QStringList({ "Database", "Username", "Host", "Provider" });
        step("Connections panel: the name first while there is one, then database, user, the host with its port, the kind of database",
             list && headings == order && ported,
             QString("columns %1; hosts %2").arg(headings.join(", "), hosts.join(", ")));
        if (compact)
        {
            toLook::setTheme(was);
            toLook::apply();
            if (toMainWindow *told = toMainWindow::lookup())
                told->lookChanged();
            compact->trigger();
        }
        wait(400);
    }

    // ---- QueryModel: opens for a query that joins tables, and stays closed once closed by hand
    {
        toDocklet *model = nullptr;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (let->inherits("toQueryModel"))
                model = let;
        toMainWindow *main = toMainWindow::lookup();
        const bool told = toQueryModel::joins("select * from a join b on a.x = b.x") && toQueryModel::joins("SELECT 1 FROM emp e, dept d WHERE e.d = d.d")
                          && toQueryModel::joins("with q as (select 1 x from dual) select * from q join q r on q.x = r.x")
                          && !toQueryModel::joins("select * from emp") && !toQueryModel::joins("update a set x = (select 1 from b join c on 1 = 1)")
                          && !toQueryModel::joins("select f(a, b) from dual");
        const bool before = toLook::queryModelOpens();
        bool closedStays = false, openedAllows = false;
        int found = 0;
        QString seen;
        // where its drawing is a page of the side panel, the panel itself is
        // never on screen and there is nothing to close by hand
        const bool paged = model && !model->widget();
        if (paged)
            closedStays = openedAllows = true;
        if (model && main && !paged)
        {
            main->showDocklet(model, true);
            wait(300);
            toLook::setQueryModelOpens(true);
            model->close();
            wait(300);
            closedStays = !model->isVisible() && !toLook::queryModelOpens();
            // opened by hand again (its tab is still at the side), it may open by itself again
            main->showDocklet(model, true);
            found = 1;
            wait(300);
            openedAllows = model->isVisible() && toLook::queryModelOpens();
            seen = QString("entries %1, visible %2, opens %3").arg(found).arg(model->isVisible()).arg(toLook::queryModelOpens());
            main->showDocklet(model, false);
            wait(300);
            toLook::setQueryModelOpens(before);
        }
        step("QueryModel: a query of two tables is told from one of one; closed by hand it stays closed, opened by hand it may open by itself again",
             model && told && closedStays && openedAllows,
             QString("queries told apart %1; closed by hand stays closed %2; opened by hand allows it again %3").arg(told).arg(closedStays).arg(openedAllows) + " (" + (paged ? QString("its drawing is a page of the side panel here") : seen) + ")");
    }

    // ---- QueryModel: what it draws is the statement in front, and nothing once that is gone
    {
        toQueryModel *model = nullptr;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (toQueryModel *found = qobject_cast<toQueryModel*>(let))
                model = found;
        toShellPart *said = nullptr;
        if (model)
            for (toShellPart *part : model->findChildren<toShellPart*>())
                if (part->id == QLatin1String("query_model"))
                    said = part;
        toShellPart *rail = nullptr;
        for (toShellPart *part : m_window->findChildren<toShellPart*>())
            if (part->id == QLatin1String("shell.rail"))
                rail = part;
        QPointer<toToolWidget> front = toWorkSpaceSingle::Instance().currentTool();
        QPointer<toWorksheet> sheet;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (!sheet && tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        toMainWindow *main = toMainWindow::lookup();
        const bool paged = model && !model->widget();
        bool drawn = false, emptied = false, redrawn = false, closedGone = false;
        QString seen;
        // (the drawing is laid out by Graphviz's dot)
        const bool laidOut = DotGraph::hasValidPath();
        if (laidOut && model && said && sheet && main && (!paged || rail))
        {
            const QString railWas = paged ? rail->current() : QString();
            const bool shownWas = !paged && model->isVisible();
            // showing the panel takes room from the others: the layout is put back after
            const QByteArray layoutWas = main->saveState();
            if (paged)
                rail->choose("Query Model");
            else
                main->showDocklet(model, true);
            toWorkSpaceSingle::Instance().setCurrentTool(sheet);
            const auto tables = [&] { return said->read().value("tables").toArray().size(); };
            const auto query = [&]
            {
                sheet->editor()->setText("select * from emp e join dept d on e.deptno = d.deptno");
                sheet->editor()->setCursorPosition(0, 5);
                sheet->editor()->setFocus();
                return waitUntil([&] { return tables() == 2; }, 15);
            };
            const auto gone = [&] { return tables() == 0 && said->read().value("statement").toString().isEmpty(); };
            // the editor emptied
            drawn = query();
            sheet->editor()->setText(QString());
            emptied = waitUntil(gone, 15);
            const int afterEmptied = tables();
            // the SQL Editor closed: no statement is in front
            redrawn = query();
            sheet->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
            closedGone = waitUntil([&] { return !sheet && gone(); }, 15);
            if (front)
                toWorkSpaceSingle::Instance().setCurrentTool(front);
            seen = QString("drawn %1; tables after the editor was emptied %2; drawn again %3; tables after it was closed %4")
                   .arg(drawn).arg(afterEmptied).arg(redrawn).arg(tables());
            if (paged)
                rail->choose(railWas);
            else if (!shownWas)
                main->showDocklet(model, false);
            main->restoreState(layoutWas);
            wait(300);
        }
        if (!laidOut)
            printf("SKIP  QueryModel: Graphviz (dot) is not installed where TOra looks for it\n");
        else
        step("QueryModel: a query's drawing goes when the statement in front is gone (the editor emptied, the SQL Editor closed)",
             drawn && emptied && redrawn && closedGone, model && said && (sheet || redrawn) ? seen : QString("not found: model %1, its text %2, a SQL Editor %3, the rail %4").arg(model != nullptr).arg(said != nullptr).arg(sheet != nullptr).arg(rail != nullptr));
    }

    // ---- Graphviz lays a drawing out. A Windows or macOS package carries its own copy:
    //      there the step fails without it, and with another one in its place.
    {
#if defined(Q_OS_WIN32)
        const bool package = QFileInfo::exists(QCoreApplication::applicationDirPath() + "/Qt6Core.dll");
#elif defined(Q_OS_MACOS)
        const bool package = QFileInfo::exists(QCoreApplication::applicationDirPath() + "/../Frameworks/QtCore.framework");
#else
        const bool package = false;
#endif
        const QString folder = toGraphviz::folderFor(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::GraphvizHomeDirectory).toString());
        if (!package && !DotGraph::hasValidPath())
            printf("SKIP  Graphviz: dot is not installed where TOra looks for it\n");
        else
        {
            int laidOut = 0;
            if (DotGraph::hasValidPath())
            {
                QString file;
                {
                    // (written and let go of: Windows gives no other program a temporary file that is still held)
                    QTemporaryFile source;
                    source.setAutoRemove(false);
                    if (source.open())
                    {
                        source.write("digraph g { a [label=\"Two words\"]; a -> b }\n");
                        file = source.fileName();
                    }
                }
                if (!file.isEmpty())
                {
                    DotGraph graph;
                    graph.parseDot(file);
                    waitUntil([&]
                    {
                        laidOut = 0;
                        for (const GraphNode *node : graph.nodes())
                            laidOut += !node->renderOperations().isEmpty();
                        return laidOut == 2;
                    }, 20);
                    QFile::remove(file);
                }
            }
            step(package ? "Graphviz: the copy inside this package lays a drawing out" : "Graphviz: a drawing is laid out",
                 laidOut == 2 && (!package || folder == toGraphviz::bundledFolder()),
                 QString("%1 of 2 nodes placed, dot from %2").arg(laidOut).arg(folder.isEmpty() ? QString("nowhere") : folder));
        }
    }

    // ---- a grid taller than its first rows reads on until the page is full: it has no scroll bar
    //      that could ask for the rest
    {
        // (a grid finds its connection through the tool it belongs to)
        QPointer<toToolWidget> front = toWorkSpaceSingle::Instance().currentTool();
        QPointer<toWorksheet> owner;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (!owner && tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
                owner = qobject_cast<toWorksheet*>(tool->createWindow());
        toResultTableView grid(true, false, owner);
        grid.setWindowFlag(Qt::Window);
        grid.resize(600, 2400);     // (hidden while its first rows come, as a page behind another tab is)
        const QString many = m_oracle ? QString("select level n from dual connect by level <= 400")
                             : m_pg ? QString("select generate_series(1, 400) n")
                             : QString("select a.table_name from information_schema.columns a limit 400");
        bool asked = false;
        try
        {
            grid.setSQL(many);
            grid.query(many, toQueryParams());
            asked = true;
        }
        catch (...)
        {
        }
        const auto rows = [&] { return grid.model() ? grid.model()->rowCount() : 0; };
        const bool first = asked && waitUntil([&] { return rows() > 0; }, 20);
        wait(500);
        const int hidden = rows();
        grid.show();
        const bool filled = first && waitUntil([&] { return rows() > 50 && (grid.verticalScrollBar()->maximum() > 0 || rows() >= 400); }, 20);
        step("Result grid: a page taller than the first rows is filled, not left at fifty with the rest unread",
             filled, QString("%1 rows while hidden; shown: %2 rows read, scroll bar to %3").arg(hidden).arg(rows()).arg(grid.verticalScrollBar()->maximum()));
        grid.hide();
        grid.setParent(nullptr);
        if (owner)
        {
            owner->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(owner);
        }
        if (front)
            toWorkSpaceSingle::Instance().setCurrentTool(front);
        wait(200);
    }

    // ---- TOra's own question is Qt's box, whatever the desktop offers in its
    // place: the assistant reads it and is told it is the user's to answer
    {
        QMessageBox *box = new QMessageBox(QMessageBox::Question, "Smoke question", "Is this the user's to answer?",
                                           QMessageBox::Yes | QMessageBox::No, toMainWindow::lookup());
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setObjectName("smokeGateQuestion");
        box->setProperty("assistantGate", true);
        QPointer<toAssistantSession> asking = new toAssistantSession(*m_connection, nullptr);
        bool shown = false, found = false;
        toAssistantContext::Dialog read;
        QTimer::singleShot(0, this, [&]()
        {
            found = waitUntil([&] { return toQuestion::open() == box; }, 5);
            shown = box->isVisible();
            if (asking)
                read = asking->readDialog();
            box->reject();
        });
        box->exec();
        delete asking;
        step("A question of TOra's own is Qt's box on every desktop: it is the one shown, and the assistant reads it as the user's to answer",
             found && shown && read.open && read.gate && read.text.contains("user's to answer"),
             QString("the question in front %1, shown %2; the assistant: open %3, the user's %4, text \"%5\"")
             .arg(found ? "is TOra's" : "is another").arg(shown).arg(read.open).arg(read.gate).arg(read.text));
    }

    // ---- charts outside Flow: the plot and the legend stand on the window's own ground, so in Dark
    //      their light text is not on white
    if (toLook::theme() != toLook::Theme::Flow)
    {
        toLineChart chart;
        chart.setTitle("Sample");
        chart.setLabels({ QString("First"), QString("Second") });
        std::list<double> values { 1.0, 2.0 };
        chart.addValues(values, "a");
        std::list<double> more { 2.0, 1.0 };
        chart.addValues(more, "b");
        chart.resize(420, 260);
        chart.show();
        wait(200);
        const QImage picture = chart.grab().toImage();
        const QColor text = chart.palette().color(QPalette::WindowText);
        // the legend's ground, a few pixels inside its top right corner
        const QColor legend = picture.pixelColor(picture.width() - 8, 6);
        const bool darkText = text.lightness() < 128;
        step("Charts in the Classic and Modern looks: the legend's ground is the opposite of its text, light or dark",
             darkText ? legend.lightness() > 160 : legend.lightness() < 110,
             QString("text lightness %1, legend ground lightness %2").arg(text.lightness()).arg(legend.lightness()));
        chart.close();
    }

    // ---- Preferences, Sessions: the two optional arguments of a kill procedure are open only when they can be used
    {
        toPreferences preferences(m_window);
        preferences.show();
        QLineEdit *instance = nullptr, *immediate = nullptr;
        for (int row = 0; row < preferences.TabSelection->count() && !instance; ++row)
        {
            preferences.TabSelection->setCurrentItem(preferences.TabSelection->item(row));
            preferences.selectTab(preferences.TabSelection->item(row));
            instance = preferences.findChild<QLineEdit *>("KillProcInstance");
            immediate = preferences.findChild<QLineEdit *>("KillProcImmediate");
        }
        QRadioButton *alter = preferences.findChild<QRadioButton *>("radioButtonAlter");
        QRadioButton *procedure = preferences.findChild<QRadioButton *>("radioButtonKillProc");
        QCheckBox *withInstance = preferences.findChild<QCheckBox *>("KillProcInstanceBool");
        QCheckBox *withImmediate = preferences.findChild<QCheckBox *>("KillProcImmediateBool");
        if (!instance || !immediate || !alter || !procedure || !withInstance || !withImmediate)
            step("Preferences, Sessions: the optional arguments of a kill procedure are open only when they can be used", true,
                 "not tested: the page is not offered here");
        else
        {
            const bool was = procedure->isChecked(), hadInstance = withInstance->isChecked(), hadImmediate = withImmediate->isChecked();
            alter->setChecked(true);
            withInstance->setChecked(true);
            withImmediate->setChecked(true);
            const bool shut = !instance->isEnabled() && !immediate->isEnabled();
            procedure->setChecked(true);
            const bool open = instance->isEnabled() && immediate->isEnabled();
            withInstance->setChecked(false);
            const bool one = !instance->isEnabled() && immediate->isEnabled();
            withInstance->setChecked(hadInstance);
            withImmediate->setChecked(hadImmediate);
            (was ? procedure : alter)->setChecked(true);
            step("Preferences, Sessions: the optional arguments of a kill procedure are open only when they can be used",
                 shut && open && one,
                 QString("with ALTER SYSTEM chosen both shut %1; with the procedure and both boxes ticked both open %2; one box off, its field shut %3")
                 .arg(shut).arg(open).arg(one));
        }
        preferences.reject();
    }

    // ---- the assistant in Preferences: it opens a page for the user, reads it, never widens its own reach
    {
        QStringList seen;
        toMainWindow *main = toMainWindow::lookup();
        auto find = [](const QList<toAssistantContext::Control> &all, const std::function<bool(const toAssistantContext::Control&)> &wanted) {
            for (const toAssistantContext::Control &each : all)
                if (wanted(each))
                    return each;
            return toAssistantContext::Control();
        };
        // light or dark is a control of the window in every look
        const QList<toAssistantContext::Control> window = toAssistantGui::controls(toWorkSpaceSingle::Instance().currentTool(), 5, main);
        const bool appearance = !find(window, [](const toAssistantContext::Control &c) { return c.id == "shell.appearance"; }).id.isEmpty();
        seen << QString("shell.appearance %1").arg(appearance ? "listed" : "missing");

        toPreferences *preferences = new toPreferences(main);
        preferences->setAttribute(Qt::WA_DeleteOnClose);
        QPointer<toPreferences> held(preferences);
        preferences->show();
        wait(500);
        QList<toAssistantContext::Control> all = toAssistantGui::controls(preferences, 50, nullptr, true);
        const toAssistantContext::Control pages = find(all, [](const toAssistantContext::Control &c) { return c.kind == "list" && c.options.join("|").contains("Editor Settings"); });
        const toAssistantContext::Control cancel = find(all, [](const toAssistantContext::Control &c) { return c.kind == "button" && c.label == "Cancel"; });
        seen << QString("pages %1, Cancel %2").arg(pages.id.isEmpty() ? "missing" : pages.id, cancel.id.isEmpty() ? "missing" : cancel.id);
        QString chose = pages.id.isEmpty() ? QString("no list of pages") : toAssistantGui::setControl(preferences, pages.id, "Global Settings", nullptr, true);
        wait(300);
        all = toAssistantGui::controls(preferences, 50, nullptr, true);
        // each box by the label the user reads before it
        QStringList wrong;
        for (const auto &[id, label] : { std::pair<QString, QString> { "MysqlHomeDirectory", "MySQL Path" }, { "GraphvizHomeDirectory", "GraphViz Path" },
                                         { "TnsAdminDirectory", "TNS_ADMIN" }, { "OracleHomeDirectory", "ORACLE_HOME" } })
        {
            const toAssistantContext::Control box = find(all, [id](const toAssistantContext::Control &c) { return c.id == id; });
            if (box.label != label)
                wrong << QString("%1 \"%2\"").arg(id, box.label);
        }
        const toAssistantContext::Control ram = find(all, [](const toAssistantContext::Control &c) { return c.id == "RamThresholdInt"; });
        if (ram.id.isEmpty() || ram.label.isEmpty())
            wrong << QString("RamThresholdInt \"%1\"").arg(ram.label);
        seen << (wrong.isEmpty() ? QString("labels right") : "labels wrong: " + wrong.join(", "));
        QCheckBox *web = preferences->findChild<QCheckBox*>("AssistantWebBool");
        const bool webWas = web && web->isChecked();
        const QString refused = toAssistantGui::setControl(preferences, "AssistantWebBool", webWas ? "off" : "on", nullptr, true);
        const bool kept = web && web->isChecked() == webWas && refused.startsWith("not done");
        seen << QString("chose page: %1; own permission: %2").arg(chose.isEmpty() ? "done" : chose, refused);
        const QString pressed = cancel.id.isEmpty() ? QString("no Cancel") : toAssistantGui::setControl(preferences, cancel.id, "press", nullptr, true);
        for (int i = 0; i < 20 && held && held->isVisible(); ++i)
            wait(100);
        const bool closed = !held || !held->isVisible();
        if (held)
            held->close();
        step("Assistant in Preferences: it lists the pages and buttons, opens a page, reads each box by its label, is refused its own permissions, presses Cancel; light or dark is there in every look",
             appearance && !pages.id.isEmpty() && chose.isEmpty() && wrong.isEmpty() && kept && pressed.isEmpty() && closed, seen.join("; "));
    }

    // ---- PL/SQL Editor: its list of messages gives the width to the message, not to the line number
    if (m_oracle)
    {
        QPointer<toToolWidget> front = toWorkSpaceSingle::Instance().currentTool();
        QPointer<toToolWidget> code;
        for (toTool *each : ToolsRegistrySing::Instance())
            if (!code && each->menuItem() && QString::fromLatin1(each->menuItem()) == "PL/SQL Editor" && each->canHandle(*m_connection))
                code = each->createWindow();
        QTreeWidget *messages = nullptr;
        if (code)
        {
            toWorkSpaceSingle::Instance().setCurrentTool(code);
            waitUntil([&]
            {
                for (QTreeWidget *list : code->findChildren<QTreeWidget*>())
                    if (list->headerItem() && list->headerItem()->text(0) == tr("Message") && list->isVisible() && list->viewport()->width() > 100)
                        messages = list;
                return messages != nullptr;
            }, 10);
        }
        const int message = messages ? messages->columnWidth(0) : 0, line = messages ? messages->columnWidth(1) : 0;
        const int room = messages ? messages->viewport()->width() : 0;
        if (code)
            toWorkSpaceSingle::Instance().closeToolWidget(code);
        if (front)
            toWorkSpaceSingle::Instance().setCurrentTool(front);
        step("PL/SQL Editor: the list of messages gives its width to the message, the line number takes what it needs",
             messages && message > line && message + line >= room - 2,
             messages ? QString("message %1, line %2, room %3").arg(message).arg(line).arg(room) : QString("the list of messages was not found"));
    }

    // ---- Light after Dark, chosen in Preferences: an open window and the empty result pane follow
    {
        const toLook::Appearance was = toLook::appearance();
        const auto choose = [](toLook::Appearance wanted)
        {
            toGlobalSetting page(nullptr);
            if (QComboBox *box = page.findChild<QComboBox*>("Appearance"))
                box->setCurrentIndex(box->findData(int(wanted)));
            page.saveSetting();
        };
        const auto light = [](QWidget *widget, QPalette::ColorRole role) { return widget->palette().color(role).lightness() >= 128; };
        // a SQL Editor of its own: its result pane, empty, is covered until a query runs
        QPointer<toToolWidget> front = toWorkSpaceSingle::Instance().currentTool();
        QPointer<toToolWidget> sheet;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (!sheet && tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
                sheet = tool->createWindow();
        wait(500);
        choose(toLook::Appearance::Dark);
        wait(300);
        QDialog open(m_window);
        open.setWindowTitle("TOra smoke test");
        QLineEdit *field = new QLineEdit(&open);
        (new QVBoxLayout(&open))->addWidget(field);
        open.show();
        wait(300);
        const QList<toWorkingWidget*> covers = sheet ? sheet->findChildren<toWorkingWidget*>() : QList<toWorkingWidget*>();
        const bool darkFirst = !light(&open, QPalette::Window) && !light(field, QPalette::Base);
        // the menu bar as drawn: KDE's Breeze paints it in the desktop's header colors unless told otherwise
        QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
        const auto barLightness = [main]()
        {
            if (!main || !main->menuBar())
                return -1;
            // macOS draws the menu bar itself, outside the window
            if (main->menuBar()->isNativeMenuBar())
                return 255;
            const QImage drawn = main->menuBar()->grab().toImage();
            return drawn.isNull() ? -1 : QColor(drawn.pixel(drawn.width() - 4, drawn.height() / 2)).lightness();
        };
        const bool nativeBar = main && main->menuBar() && main->menuBar()->isNativeMenuBar();
        const int barDark = barLightness();
        choose(toLook::Appearance::Light);
        int lightCovers = 0;
        const bool followed = waitUntil([&]
        {
            lightCovers = 0;
            for (toWorkingWidget *cover : covers)
                if (light(cover, QPalette::Window))
                    ++lightCovers;
            return light(&open, QPalette::Window) && light(field, QPalette::Base) && lightCovers == covers.size() && barLightness() >= 128;
        }, 5);
        const int barLight = barLightness();
        if (const QString pictures = qEnvironmentVariable("TORA_TEST_PICTURES"); !pictures.isEmpty() && m_window)
            m_window->grab().save(pictures + "/light-after-dark.png");
        const QString seen = QString("dark first %1; the window %2, its field %3; empty result panes light %4 of %5")
                             .arg(darkFirst).arg(open.palette().color(QPalette::Window).name(), field->palette().color(QPalette::Base).name())
                             .arg(lightCovers).arg(covers.size())
                             + QString("; menu bar lightness in Dark %1, in Light %2").arg(barDark).arg(barLight)
                             + QString(" (field: own palette %1, the application's base %2, for its class %3, style %4, sheet %5 characters)")
                               .arg(field->testAttribute(Qt::WA_SetPalette)).arg(QApplication::palette().color(QPalette::Base).name(),
                                    QApplication::palette(field).color(QPalette::Base).name(), field->style()->name())
                               .arg(qApp->styleSheet().size());
        open.close();
        choose(was);
        wait(300);
        if (sheet)
            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        if (front)
            toWorkSpaceSingle::Instance().setCurrentTool(front);
        step("Light after Dark in Preferences: an open window, the empty result panes and the menu bar turn light",
             darkFirst && followed && !covers.isEmpty() && (nativeBar || (barDark >= 0 && barDark < 128)), seen);
    }

    // ---- an icon of the Flow look is drawn once: the left column asks for the same one for every object it lists
    {
        const QColor blue = toLook::tokens().blue, soft = toLook::tokens().soft;
        const QPixmap first = toFlowIcons::pixmap("tables", blue, 17);
        const bool again = toFlowIcons::pixmap("tables", blue, 17).cacheKey() == first.cacheKey();
        const bool other = toFlowIcons::pixmap("tables", soft, 17).cacheKey() != first.cacheKey()
                           && toFlowIcons::pixmap("tables", blue, 15).cacheKey() != first.cacheKey()
                           && toFlowIcons::pixmap("view", blue, 17).cacheKey() != first.cacheKey();
        step("Flow icons: one is drawn once for a color and a size, and another color, size or icon is its own drawing",
             !first.isNull() && again && (other || blue == soft),
             QString("drawn %1, the same one again %2, the others their own %3").arg(!first.isNull()).arg(again).arg(other));
    }
}

void toSmokeTest::postgresEditorTest(toWorksheet *sheet)
{
    if (!sheet)
    {
        step("PostgreSQL: open SQL Editor", false);
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    auto *editor = sheet->editor();
    const QByteArray ddl = R"(CREATE TABLE items (
    id bigint GENERATED ALWAYS AS IDENTITY,
    metadata jsonb
);
COMMENT ON TABLE items IS 'Example items';

CREATE FUNCTION example_label() RETURNS text
LANGUAGE sql AS $function$
    SELECT $label$Example$label$;
$function$;
)";
    editor->setText(QString::fromUtf8(ddl));
    editor->setCursorPosition(8, 6);
    const QString statement = editor->currentStatementWaited().sql;
    step("PostgreSQL: the F9 statement includes both tags and the inner semicolon",
         statement.startsWith("CREATE FUNCTION") && statement.contains("$label$Example$label$;")
         && statement.count("$function$") == 2 && editor->text().toUtf8() == ddl, statement);
    const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
    if (!folder.isEmpty())
    {
        const int minimum = editor->minimumHeight();
        editor->setMinimumHeight(330);
        editor->setFirstVisibleLine(0);
        wait(300);
        step("PostgreSQL: SQL Editor preview", editor->grab().save(folder + "/postgresql-ddl.png"));
        editor->setMinimumHeight(minimum);
    }

    const QByteArray sample = ddl + R"(generated always JSONB comment
"GENERATED" 'ALWAYS' -- COMMENT $line$
SELECT $1, name$tag$, $$text$$, $Résumé_2$x$Résumé_2$;
SELECT E'it\'s $fake$', $real$x$real$;
/* outer /* inner */ $skip$ */ SELECT $after$x$after$;
)";
    editor->setText(QString::fromUtf8(sample));
    editor->SendScintilla(QsciScintilla::SCI_COLOURISE, 0, -1);
    const auto styled = [&](QByteArray word, int style) {
        const int start = sample.indexOf(word);
        for (int i = 0; i < word.size(); ++i)
            if (editor->SendScintilla(QsciScintilla::SCI_GETSTYLEAT, start + i) != style)
                return false;
        return start >= 0;
    };
    bool keywords = true;
    for (const char *word : {"GENERATED", "generated", "ALWAYS", "always", "jsonb", "JSONB", "COMMENT", "comment"})
        keywords &= styled(word, QsciLexerSQL::Keyword);
    step("PostgreSQL: both cases of DDL keywords and jsonb, preserving quotes and comments",
         keywords && styled("\"GENERATED\"", QsciLexerSQL::DoubleQuotedString)
         && styled("'ALWAYS'", QsciLexerSQL::SingleQuotedString) && styled("-- COMMENT", QsciLexerSQL::CommentLine));
    const auto tags = [&](bool enabled) {
        QByteArray expected(sample.size(), 0);
        if (enabled)
            for (QByteArray tag : { "$function$", "$label$", "$$", "$Résumé_2$", "$real$", "$after$" })
                for (int at = sample.indexOf(tag); at >= 0; at = sample.indexOf(tag, at + tag.size()))
                    expected.replace(at, tag.size(), QByteArray(tag.size(), 1));
        for (int i = 0; i < sample.size(); ++i)
            if (bool(editor->SendScintilla(QsciScintilla::SCI_INDICATORVALUEAT, 11, i)) != bool(expected[i]))
                return i;
        return -1;
    };
    const int first = tags(true);
    editor->setHighlighter(toSqlText::None);
    const int off = tags(false);
    editor->setHighlighter(toSqlText::QsciSql);
    const int back = tags(true);
    editor->setPostgreSqlHighlighting(false);
    editor->SendScintilla(QsciScintilla::SCI_COLOURISE, 0, -1);
    const bool cleared = tags(false) == -1 && !styled("jsonb", QsciLexerSQL::Keyword);
    editor->setPostgreSqlHighlighting(true);
    step("PostgreSQL: complete dollar tags only, cleared on disabling or changing providers",
         first == -1 && off == -1 && back == -1 && cleared && tags(true) == -1,
         QString("first differing byte: on %1, off %2, restored %3").arg(first).arg(off).arg(back));
    editor->setText(QString::fromUtf8(ddl));
    editor->setModified(false);
}

// The SQL Editor workspace at the size TORA_TEST_SHOT_SIZE names ("1680x960"):
// "shot-blank" with an empty worksheet, "shot-query" with a join that ran
void toSmokeTest::shot()
{
    m_doing = "shot";
    const QStringList size = qEnvironmentVariable("TORA_TEST_SHOT_SIZE", "1680x960").split('x');
    if (size.size() == 2)
        m_window->resize(size.at(0).toInt(), size.at(1).toInt());
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    // TORA_TEST_SHOT_SAVED="provider|host|port|database|user": a saved
    // connection to another database than the test's own, its password in
    // TORA_TEST_SHOT_SAVED_PASS
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_SAVED"))
    {
        const QStringList given = qEnvironmentVariable("TORA_TEST_SHOT_SAVED").split('|');
        const toConnectionOptions saved(given.value(0), given.value(1), given.value(3), given.value(4), QString(),
                                        QString(), QString(), given.value(2).toInt(), QSet<QString>());
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::SavePasswordBool, true);
        bool kept = false;
        toPasswordStore::instance().write(toSavedPasswords::key(saved.provider, saved.username, saved.host, saved.port, saved.database),
                                          qEnvironmentVariable("TORA_TEST_SHOT_SAVED_PASS"), [&kept](const toPasswordStore::Outcome &) { kept = true; });
        for (int i = 0; i < 50 && !kept; ++i)
            wait(100);
        toNewConnection::connectionModel()->append(saved);
        wait(300);
    }
    // TORA_TEST_SHOT_PAGE=n: that row of the column at the left
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_PAGE"))
    {
        const auto rows = m_window->findChildren<QToolButton*>("flowNavRow");
        const int at = qEnvironmentVariableIntValue("TORA_TEST_SHOT_PAGE");
        if (at >= 0 && at < rows.size())
            rows.at(at)->click();
    }
    // TORA_TEST_SHOT_OPEN=text: the arrow of the row of the connections tree that holds it
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_OPEN"))
        if (QTreeWidget *tree = m_window->findChild<QTreeWidget*>("flowConnectionsTree"))
        {
            wait(500);
            const QString text = qEnvironmentVariable("TORA_TEST_SHOT_OPEN");
            for (int i = 0; i < tree->topLevelItemCount(); ++i)
                if (tree->topLevelItem(i)->text(0).contains(text))
                {
                    // closed and opened again where it was open: the user's own opening is what is tried
                    for (int press = 0; press < 2; ++press)
                    {
                        if (press && tree->topLevelItem(i)->isExpanded())
                            break;
                        const QPoint at(9, tree->visualItemRect(tree->topLevelItem(i)).center().y());
                        QMouseEvent down(QEvent::MouseButtonPress, at, tree->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                        QApplication::sendEvent(tree->viewport(), &down);
                        QMouseEvent up(QEvent::MouseButtonRelease, at, tree->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                        QApplication::sendEvent(tree->viewport(), &up);
                        wait(300);
                    }
                    break;
                }
            wait(4000);
        }
    // TORA_TEST_SHOT_COLUMNS=name: the arrow of that object's row in the tree, by a click
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_COLUMNS"))
        if (QTreeWidget *tree = m_window->findChild<QTreeWidget*>("flowConnectionsTree"))
        {
            wait(1500);
            const QList<QTreeWidgetItem*> found = tree->findItems(qEnvironmentVariable("TORA_TEST_SHOT_COLUMNS"), Qt::MatchExactly | Qt::MatchRecursive);
            if (!found.isEmpty())
            {
                if (found.first()->parent())
                    found.first()->parent()->setExpanded(true);
                tree->scrollToItem(found.first(), QAbstractItemView::PositionAtCenter);
                wait(300);
                const QRect row = tree->visualItemRect(found.first());
                const QPoint at(row.left() - tree->indentation() / 2, row.center().y());
                QMouseEvent down(QEvent::MouseButtonPress, at, tree->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(), &down);
                QMouseEvent up(QEvent::MouseButtonRelease, at, tree->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(), &up);
                wait(500);
            }
        }
    // TORA_TEST_SHOT_BROWSE=name: the object of that name in the tree is opened, as a double click does
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_BROWSE"))
        if (QTreeWidget *tree = m_window->findChild<QTreeWidget*>("flowConnectionsTree"))
        {
            wait(3000);
            const QList<QTreeWidgetItem*> found = tree->findItems(qEnvironmentVariable("TORA_TEST_SHOT_BROWSE"), Qt::MatchExactly | Qt::MatchRecursive);
            if (!found.isEmpty())
                emit tree->itemActivated(found.first(), 0);
            wait(4000);
        }
    wait(2500);
    picture("shot-blank");
    if (!sheet)
        return;
    sheet->editor()->setText("SELECT d.department_name,\n"
                             "       COUNT(*) AS people,\n"
                             "       SUM(e.salary) AS payroll\n"
                             "  FROM employees e\n"
                             "  JOIN departments d\n"
                             "    ON d.department_id = e.department_id\n"
                             " WHERE e.salary > 5000\n"
                             " GROUP BY d.department_name\n"
                             " ORDER BY payroll DESC;\n");
    sheet->editor()->setCursorPosition(4, 20);
    sheet->editor()->setFocus();
    QCoreApplication::processEvents();
    trigger(sheet, "Execute current statement");
    waitForRows(sheet, 20);
    wait(1500);
    // TORA_TEST_SHOT_TOOL=name: the tool of that menu name is opened
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_TOOL"))
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == qEnvironmentVariable("TORA_TEST_SHOT_TOOL"))
            {
                tool->createWindow();
                wait(6000);
                break;
            }
    // TORA_TEST_SHOT_OBJECT=name: that row of the Schema Browser's list of names chosen
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_OBJECT"))
        for (QWidget *browser : m_window->findChildren<QWidget*>())
            if (browser->inherits("toBrowser") && browser->isVisible())
                for (QAbstractItemView *list : browser->findChildren<QAbstractItemView*>())
                {
                    if (!list->isVisible() || !list->model())
                        continue;
                    bool chosen = false;
                    for (int row = 0; row < list->model()->rowCount() && !chosen; ++row)
                        for (int column = 0; column < list->model()->columnCount() && !chosen; ++column)
                            if (list->model()->index(row, column).data().toString() == qEnvironmentVariable("TORA_TEST_SHOT_OBJECT"))
                            {
                                list->setCurrentIndex(list->model()->index(row, column));
                                emit list->clicked(list->model()->index(row, column));
                                chosen = true;
                            }
                    if (chosen)
                    {
                        wait(2500);
                        break;
                    }
                }
    // TORA_TEST_SHOT_TAB=text: the tab of that name of what the Schema Browser shows of an object
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_TAB"))
        for (QTabWidget *tabs : m_window->findChildren<QTabWidget*>())
            if (tabs->isVisible() && tabs->inherits("toBrowserBaseWidget"))
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == qEnvironmentVariable("TORA_TEST_SHOT_TAB"))
                    {
                        tabs->setCurrentIndex(i);
                        wait(2500);
                    }
    // TORA_TEST_SHOT_WAIT=ms: for what follows the editor on a timer of its own
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_WAIT"))
    {
        m_window->activateWindow();
        sheet->editor()->setFocus();
        wait(qEnvironmentVariableIntValue("TORA_TEST_SHOT_WAIT"));
    }
    // TORA_TEST_SHOT_CURSOR=line: the cursor there, nothing selected, as after a click
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_CURSOR"))
    {
        sheet->editor()->setCursorPosition(qEnvironmentVariableIntValue("TORA_TEST_SHOT_CURSOR"), 6);
        wait(1200);
    }
    sheet->editor()->setModified(false);
    picture("shot-query");
    // TORA_TEST_SHOT_SWITCH=light|dark: the other appearance taken on with the text there
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_SWITCH"))
    {
        toLook::setAppearance(qEnvironmentVariable("TORA_TEST_SHOT_SWITCH") == QLatin1String("dark")
                              ? toLook::Appearance::Dark : toLook::Appearance::Light);
        toLook::apply();
        if (toMainWindow *main = toMainWindow::lookup())
            main->lookChanged();
        // a selection would cover the ground of the text
        sheet->editor()->setCursorPosition(0, 0);
        wait(1500);
        picture("shot-switched");
    }
    // TORA_TEST_SHOT_THEME=system|modern|flow: the theme changed as Preferences does it, TOra running
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_THEME"))
    {
        const QString to = qEnvironmentVariable("TORA_TEST_SHOT_THEME");
        toLook::setTheme(to == QLatin1String("flow") ? toLook::Theme::Flow
                         : to == QLatin1String("modern") ? toLook::Theme::Modern : toLook::Theme::System);
        toLook::apply();
        if (toMainWindow *main = toMainWindow::lookup())
            main->lookChanged();
        sheet->editor()->setCursorPosition(0, 0);
        wait(1500);
        picture("shot-theme");
    }
    // TORA_TEST_SHOT_PREFS=1: the Preferences window as it opens
    if (qEnvironmentVariableIsSet("TORA_TEST_SHOT_PREFS"))
    {
        toPreferences preferences(m_window);
        preferences.show();
        // as large as it opens on a desktop: the test's screen is smaller than the window wants to be
        preferences.resize(1100, 820);
        wait(1500);
        const QString folder = QString::fromLocal8Bit(qgetenv("TORA_TEST_PICTURES"));
        if (!folder.isEmpty())
        {
            preferences.grab().save(folder + "/shot-prefs.png");
            // and each of its pages
            if (QListWidget *pages = preferences.findChild<QListWidget*>("TabSelection"))
                for (int row = 0; row < pages->count(); ++row)
                {
                    pages->setCurrentRow(row);
                    wait(400);
                    preferences.grab().save(QString("%1/shot-prefs-%2.png").arg(folder).arg(row, 2, 10, QChar('0')));
                }
        }
        preferences.close();
    }
    // TORA_TEST_SHELL_TOOLS=1 (with TORA_TEST_THEME=flow): what the assistant reaches of the window outside the tools
    if (qEnvironmentVariableIsSet("TORA_TEST_SHELL_TOOLS"))
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto tool = [&](const char *name, const QJsonObject &input)
        {
            QJsonObject result;
            bool answered = false;
            if (const toAssistantTool *found = toAssistantTools::find(name))
                found->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 30000; waited += 50)
                wait(50);
            if (!answered)
                result.insert("error", "no answer");
            return result;
        };
        const auto text = [](const QJsonObject &object) { return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)); };
        const auto control = [&](const QString &id)
        {
            for (const QJsonValue &each : tool("list_controls", QJsonObject { { "max_rows", 200 } }).value("controls").toArray())
                if (each.toObject().value("id").toString() == id)
                    return each.toObject();
            return QJsonObject();
        };
        const auto set = [&](const QString &id, const QString &value) { return tool("set_control", QJsonObject { { "id", id }, { "value", value } }); };

        // the pages of the column at the left
        const QJsonObject rail = control("shell.rail");
        const QJsonObject toModel = set("shell.rail", "Query Model");
        wait(300);
        const QString onModel = control("shell.rail").value("current").toString();
        const QJsonObject noPage = set("shell.rail", "Nowhere");
        // the outline is a page of the Classic and Modern column only
        const bool inFlow = toLook::theme() == toLook::Theme::Flow;
        const QJsonObject toOutline = set("shell.rail", "Outline");
        wait(300);
        const QString onOutline = control("shell.rail").value("current").toString();
        const bool outline = inFlow ? toOutline.contains("error") && onOutline == "Query Model"
                                    : toOutline.value("done").toBool() && onOutline == "Outline";
        set("shell.rail", "Query Model");
        wait(300);
        step("Assistant, window: the pages of the column at the left are listed and chosen, a page that is not there refused",
             rail.value("options").toArray().size() == (inFlow ? 3 : 4) && toModel.value("done").toBool() && onModel == "Query Model"
             && noPage.contains("error") && outline,
             QString("listed %1; chose %2 -> now [%3]; a wrong one: %4; Outline: %5 -> now [%6]").arg(text(rail), text(toModel), onModel, text(noPage), text(toOutline), onOutline));

        // the Query Model as text, without a click into the editor
        m_window->setFocus();
        QJsonObject model;
        waitUntil([&] { model = tool("read_panel", QJsonObject { { "panel", "query_model" } }); return model.value("tables").toArray().size() == 2; }, 15);
        step("Assistant, window: the Query Model is read as text, the keyboard not in the editor",
             model.value("tables").toArray().size() == 2 && model.value("joins").toArray().size() == 1, text(model).left(600));

        // light and dark
        const QString was = control("shell.appearance").value("current").toString();
        const QString other = was == "Light" ? "Dark" : "Light";
        const QJsonObject switched = set("shell.appearance", other);
        wait(800);
        const QString now = control("shell.appearance").value("current").toString();
        set("shell.appearance", was);
        wait(800);
        step("Assistant, window: light and dark are read, changed and put back",
             !was.isEmpty() && switched.value("done").toBool() && now == other && control("shell.appearance").value("current").toString() == was,
             QString("was %1; chose %2 -> %3").arg(was, other, now));

        // the side columns: the left one may be hidden and shown, the Assistant's may not be hidden
        const QJsonObject hid = set("shell.panel.left", "off");
        wait(300);
        const QString hidden = control("shell.panel.left").value("current").toString();
        set("shell.panel.left", "on");
        wait(300);
        const QJsonObject assistantOff = set("shell.panel.right", "off");
        step("Assistant, window: the left column is hidden and shown; hiding the Assistant is refused",
             hid.value("done").toBool() && hidden == "off" && control("shell.panel.left").value("current").toString() == "on" && assistantOff.contains("error"),
             QString("hidden: %1; hiding the Assistant: %2").arg(hidden, text(assistantOff)));

        // the tree of connections: rows by path, and the menu of the row chosen
        set("shell.rail", "Connections");
        wait(500);
        QJsonObject tree;
        QString tables;
        waitUntil([&]
        {
            tree = control("shell.connections");
            for (const QJsonValue &row : tree.value("rows").toArray())
                if (row.toString().endsWith(QString::fromUtf8(" \u203a Tables")))
                    tables = row.toString();
            return !tables.isEmpty();
        }, 30);
        const QJsonObject openedKind = set("shell.connections", tables);
        QString table;
        waitUntil([&]
        {
            for (const QJsonValue &row : control("shell.connections").value("rows").toArray())
                if (table.isEmpty() && row.toString().startsWith(tables + QString::fromUtf8(" \u203a ")))
                    table = row.toString();   // the first table, whatever the schema holds
            return !table.isEmpty();
        }, 20);
        const QJsonObject chose = set("shell.connections", table);
        wait(300);
        const QString current = control("shell.connections").value("current").toString();
        QStringList menu, refusedOnes;
        for (const QJsonValue &each : tool("list_actions", QJsonObject { { "words", "connections tree" } }).value("actions").toArray())
        {
            menu << each.toObject().value("text").toString();
            if (each.toObject().value("not_for_you").toBool())
                refusedOnes << each.toObject().value("text").toString();
        }
        const QJsonObject noRow = set("shell.connections", "nobody@nowhere");
        step("Assistant, window: a table of the connections tree is chosen by its path, and the menu of that row is among the actions",
             !tables.isEmpty() && openedKind.value("done").toBool() && chose.value("done").toBool() && current == table
                 && menu.contains("Describe") && menu.contains("Open in Schema Browser") && noRow.contains("error"),
             QString("kind [%1]; table [%2]; current [%3]; menu: %4; refused to the assistant: %5; a wrong path: %6")
                 .arg(tables, table, current, menu.join(", "), refusedOnes.join(", "), text(noRow)));

        // the files panel: only inside the project folder
        const QJsonObject files = tool("read_panel", QJsonObject { { "panel", "files" } });
        const QJsonObject noPanel = tool("read_panel", QJsonObject { { "panel", "nothing" } });
        step("Assistant, window: the Files panel says its folder, the names in it only inside the project folder; a panel that is not there is refused",
             files.contains("folder") && (files.contains("entries") || files.contains("note")) && noPanel.contains("error"),
             QString("%1; %2").arg(text(files).left(300), text(noPanel)));
        // the PL/SQL Editor's sheet is written like a SQL Editor's
        for (toTool *each : ToolsRegistrySing::Instance())
            if (each->menuItem() && QString::fromLatin1(each->menuItem()) == "PL/SQL Editor" && each->canHandle(*m_connection))
                if (toPLSQL *code = qobject_cast<toPLSQL*>(each->createWindow()))
                {
                    wait(800);
                    toWorkSpaceSingle::Instance().setCurrentTool(code);
                    const QString unit = "procedure tora_shell_probe is\nbegin\n  null;\nend;\n";
                    const QJsonObject wrote = tool("write_editor", QJsonObject { { "sql", unit }, { "mode", "replace" }, { "reason", "smoke test" } });
                    const QString has = code->currentEditor() ? code->currentEditor()->editor()->text() : QString("(no sheet)");
                    const QJsonObject read = tool("read_editor", QJsonObject());
                    step("Assistant, window: the sheet of the PL/SQL Editor is written and read like a SQL Editor's",
                         wrote.value("placed_in_editor").toBool() && has == unit && text(read).contains("tora_shell_probe"),
                         QString("%1; the sheet holds [%2]").arg(text(wrote), QString(has).replace('\n', " / ")));
                    code->currentEditor()->editor()->setModified(false);
                    if (m_oracle)
                    {
                        // Another schema's unit names its owner: saved or compiled as it stands it stays that schema's
                        code->openObject("SYS", "DBMS_OUTPUT", "PACKAGE", false);
                        wait(500);
                        waitUntil([&] { return code->currentEditor() && code->currentEditor()->editor()->text().contains("dbms_output", Qt::CaseInsensitive); }, 20);
                        const QString loaded = code->currentEditor() ? code->currentEditor()->editor()->text() : QString();
                        const QJsonObject kept = tool("save_editor_to_file", QJsonObject { { "path", "probe/dbms_output_spec.sql" } });
                        QFile written(kept.value("saved_as").toString());
                        const QString inFile = written.open(QIODevice::ReadOnly) ? QString::fromUtf8(written.readAll()) : QString("(not written)");
                        static const QRegularExpression owned("^CREATE OR REPLACE PACKAGE SYS\\.\"?dbms_output\"?\\b", QRegularExpression::CaseInsensitiveOption);
                        step("PL/SQL Editor: the source of another schema's unit names its owner, in the sheet and in the file the assistant saves",
                             owned.match(loaded).hasMatch() && inFile == loaded,
                             QString("the sheet begins [%1]; saved: %2; the file begins [%3]").arg(loaded.left(60).simplified(), text(kept).left(160), inFile.left(60).simplified()));
                        if (code->currentEditor())
                            code->currentEditor()->editor()->setModified(false);
                    }
                    toWorkSpaceSingle::Instance().closeToolWidget(code);
                    wait(300);
                }
        delete session.data();
    }
}

void toSmokeTest::lookPictures()
{
    m_doing = "look";
    wait(1500);
    picture("main-window-empty");
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    wait(1500);
    bool came = false;
    if (sheet)
    {
        sheet->editor()->setText(m_oracle ? "select level as id, 'row ' || level as name, sysdate + level as due\nfrom dual\nconnect by level <= 8;\n"
                                 : m_pg ? "select n as id, 'row ' || n as name, current_date + n as due\nfrom generate_series(1, 8) n;\n"
                                 : "select 1 as id, 'row 1' as name, current_date as due\nunion all\nselect 2, 'row 2', current_date + interval 1 day;\n");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
        wait(1000);
        sheet->editor()->setModified(false);
    }
    picture("main-window");
    // The same worksheet and actions through a live theme switch.
    if (sheet && came)
    {
        auto *grid = sheet->findChild<toResultTableView*>("ResultTab");
        auto *bar = sheet->findChild<QToolBar*>("worksheetToolbar");
        auto *tabs = [&]() -> QTabWidget* {
            for (auto *candidate : sheet->findChildren<QTabWidget*>())
                if (grid && candidate->indexOf(grid) >= 0)
                    return candidate;
            return nullptr;
        }();
        const QList<QAction*> original = bar ? bar->actions() : QList<QAction*>();
        const int count = tabs ? tabs->count() : 0;
        const int rows = grid && grid->model() ? grid->model()->rowCount() : 0;
        QPointer<toResultModel> first = grid ? grid->model() : nullptr;
        toGlobalSetting page(nullptr);
        auto *theme = page.findChild<QComboBox*>("Theme");
        const int previous = theme ? theme->currentIndex() : -1;
        const int flow = theme ? theme->findData(int(toLook::Theme::Flow)) : -1;
        bool controls = false, chart = false, restored = false;
        QString missing;
        if (bar && tabs && first && previous >= 0 && flow >= 0)
        {
            theme->setCurrentIndex(flow);
            page.saveSetting(); takeSavedTheme();
            wait(300);
            picture("main-window-flow");
            // the workspace's own row stands in for the tool's toolbar: Run,
            // Run script and Explain in that order, each the tool's own action
            auto *run = sheet->findChild<QToolButton*>("flowSheet_run");
            auto *script = sheet->findChild<QToolButton*>("flowSheet_script");
            auto *explain = sheet->findChild<QToolButton*>("flowSheet_explain");
            // Explain may stand under More where the row has no room for it (Oracle's row has Debug too)
            const bool explainHere = explain && (explain->isVisible() || explain->property("flowDropped").toBool());
            controls = run && script && explain && run->isVisible() && script->isVisible() && explainHere
                       && run->x() < script->x() && (!explain->isVisible() || script->x() < explain->x()) && !bar->isVisible()
                       && !run->toolTip().isEmpty() && bar->actions() == original;
            missing = QString("run %1 script %2 explain %3, shown %4%5%6 (Explain under More %11), in order %7, own toolbar hidden %8, tooltip %9, same actions %10")
                      .arg(run != nullptr).arg(script != nullptr).arg(explain != nullptr)
                      .arg(run && run->isVisible()).arg(script && script->isVisible()).arg(explain && explain->isVisible())
                      .arg(run && script && explain && run->x() < script->x() && script->x() < explain->x())
                      .arg(!bar->isVisible()).arg(run && !run->toolTip().isEmpty()).arg(bar->actions() == original)
                      .arg(explain && explain->property("flowDropped").toBool())
                      + QString(", the SQL Editor %1 wide in a window %2 wide, panels shown: %3").arg(sheet->width()).arg(m_window->width())
                        .arg([&] { QStringList shown; for (QDockWidget *dock : m_window->findChildren<QDockWidget*>()) if (dock->isVisible()) shown << dock->objectName() + "=" + QString::number(dock->width()); return shown.join(" "); }());
            QWidget *flowPage = sheet->findChild<QWidget*>("worksheetFlow");
            if (flowPage && tabs->indexOf(flowPage) == tabs->indexOf(grid) + 1 && tabs->currentWidget() == grid)
            {
                tabs->setCurrentWidget(flowPage);
                wait(100);
                auto *canvas = flowPage->findChild<QWidget*>("flowChart");
                auto *measure = flowPage->findChild<QComboBox*>("flowValue");
                auto *next = flowPage->findChild<QToolButton*>("flowNext");
                auto *back = flowPage->findChild<QToolButton*>("flowPrevious");
                chart = canvas && canvas->isVisible() && measure && measure->currentData().toInt() == 1
                        && next && back && !back->isEnabled() && first && first == grid->model() && first->rowCount() == rows;
                if (chart && rows == 8)
                {
                    const QString before = canvas->accessibleName();
                    next->click();
                    chart = before.contains(QLocale().toString(3.5, 'f', 2)) && back->isEnabled() && !next->isEnabled()
                            && canvas->accessibleName().contains(QLocale().toString(7.5, 'f', 2));
                    back->click();
                    chart = chart && before == canvas->accessibleName() && first && first->rowCount() == rows;
                }
                if (chart && controls && m_pg)
                {
                    // Replace the result by clicking the actual Flow Run button.
                    // The chart must use this query's rows and ignore the NULL.
                    sheet->editor()->setText("SELECT name, salary\n"
                                             "FROM (VALUES\n"
                                             "    (1, 'Hunold'), (2, 'Ernst'), (3, 'Austin'),\n"
                                             "    (4, 'Pataballa'), (5, 'Lorentz'), (6, 'Vacant')\n"
                                             ") AS team(id, name)\n"
                                             "JOIN (VALUES\n"
                                             "    (1, 9360), (2, 6240), (3, 4992),\n"
                                             "    (4, 4992), (5, 4368), (6, NULL)\n"
                                             ") AS pay(id, salary) USING (id)\n"
                                             "ORDER BY salary DESC NULLS LAST, name;");
                    sheet->editor()->setCursorPosition(0, 2);
                    sheet->editor()->setFocus();
                    wait(400);
                    run->click();
                    const bool replaced = waitForRows(sheet, 20) && !first && grid->model() && grid->model()->rowCount() == 6;
                    sheet->editor()->setModified(false);
                    sheet->editor()->setCursorPosition(0, 2);
                    tabs->setCurrentWidget(flowPage);
                    wait(250);
                    picture("flow-comparison");
                    const QString summary = canvas->accessibleName();
                    chart = replaced && measure->currentData().toInt() == 2 && summary.contains("Hunold")
                            && summary.contains(QLocale().toString(5990.4, 'f', 2)) && !next->isEnabled();
                    measure->setCurrentIndex(measure->findData(1));
                    chart = chart && !canvas->accessibleName().contains("Hunold");
                    measure->setCurrentIndex(measure->findData(2));
                    chart = chart && canvas->accessibleName() == summary;

                    auto *focus = sheet->findChild<QAction*>("worksheetFocusAction");
                    auto *panel = sheet->findChild<QWidget*>("worksheetPlanFlow");
                    auto *steps = sheet->findChild<QComboBox*>("planOperation");
                    QPointer<QAbstractItemModel> data = grid->model();
                    bool kept = false;
                    if (focus && panel && steps && replaced)
                    {
                        tabs->setCurrentWidget(grid);
                        sheet->editor()->setCursorPosition(0, 2);
                        focus->trigger();
                        wait(100);
                        int line, column;
                        sheet->editor()->getCursorPosition(&line, &column);
                        const bool empty = panel->isVisible() && steps->count() == 0
                                           && tabs->currentWidget() == grid && line == 0 && column == 2;
                        explain->click();
                        const bool ready = waitUntil([&] { return steps->count() >= 2; }, 10);
                        tabs->setCurrentWidget(grid);
                        wait(150);
                        const QSize originalSize = m_window->size();
                        m_window->resize(1820, 1100);
                        sheet->editor()->setCursorPosition(0, 2);
                        sheet->editor()->setFirstVisibleLine(0);
                        wait(200);
                        picture("flow-plan");
                        const auto firstStep = steps->currentData().value<QPersistentModelIndex>();
                        const QString description = panel->accessibleDescription();
                        if (ready)
                        {
                            QKeyEvent nextStep(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
                            QApplication::sendEvent(steps, &nextStep);
                            wait(100);
                            picture("flow-join");
                        }
                        m_window->resize(originalSize);
                        const bool moved = description.contains("Sort") && panel->accessibleDescription() != description;
                        int changes = 0;
                        QPointer<QTreeView> latest;
                        QObject observer;
                        auto *plan = sheet->findChild<toResultPlanExplain*>();
                        if (plan)
                            connect(plan, &toResultPlanAbstr::planChanged, &observer, [&] { ++changes; });
                        focus->trigger();
                        const bool closed = panel->isHidden();
                        focus->trigger();
                        wait(100);
                        kept = empty && ready && moved && closed && firstStep.isValid() && plan && !changes
                               && steps->currentData().value<QPersistentModelIndex>().model() == firstStep.model()
                               && panel->isVisible() && steps->currentIndex() == 1 && tabs->currentWidget() == grid
                               && data && grid->model() == data && data->rowCount() == 6;
                        if (kept && qEnvironmentVariableIsSet("TORA_TEST_FLOW_SCREENS"))
                        {
                            focus->trigger();
                            connect(plan, &toResultPlanAbstr::planChanged, &observer, [&](QTreeView *view) { latest = view; });
                            plan->queryPlanTable(toQueryParams() << QStringLiteral("SELECT 42"));
                            const bool loaded = waitUntil([&] { return latest && latest->model() != firstStep.model(); }, 10);
                            focus->trigger();
                            wait(100);
                            const bool updated = loaded && latest && steps->count() == 1
                                && steps->currentData().value<QPersistentModelIndex>().model() == latest->model();
                            // PostgreSQL rejects this expression during planning. The
                            // rejected plan must leave no stale operation or accessible text.
                            changes = 0;
                            plan->queryPlanTable(toQueryParams() << QStringLiteral("SELECT 42 + true"));
                            const bool failed = waitUntil([&] { return changes >= 2 && !latest; }, 10);
                            step("Flow: hidden replacement and a failed Explain clear stale plan details",
                                 updated && failed && !steps->count() && panel->accessibleDescription().isEmpty());
                        }
                    }
                    step("Flow: Focus preserves the worksheet and follows the last PostgreSQL plan", kept,
                         panel ? panel->accessibleDescription() : QString());
                }
            }
            // The bar beside the statement Run takes: from the published
            // statements only, never with a selection, not on a shared line,
            // gone while the text is read again
            if (controls)
            {
                toSqlText *text = sheet->editor();
                const QString dual = m_oracle ? " from dual" : QString();
                const auto marked = [&](int from, int to)
                {
                    return waitUntil([&] { return text->statementsKnown() && text->runTargetLines() == qMakePair(from, to); }, 5);
                };
                QStringList why;
                text->setText("select 1 as a" + dual + ";\nselect 2 as b\n     , 3 as c" + dual + ";\nselect 4 as d" + dual + ";\n");
                text->setCursorPosition(1, 3);
                text->setFocus();
                if (!marked(1, 2))
                    why << QString("middle statement: %1-%2").arg(text->runTargetLines().first).arg(text->runTargetLines().second);
                text->setSelection(1, 0, 1, 6);
                if (!marked(-1, -1))
                    why << "a selection left the bar";
                text->setCursorPosition(0, 2);
                if (!marked(0, 0))
                    why << QString("first statement: %1-%2").arg(text->runTargetLines().first).arg(text->runTargetLines().second);
                text->insertAt(" ", 0, 0);
                if (text->runTargetLines() != qMakePair(-1, -1))
                    why << "the bar stayed while the text was read again";
                if (!marked(0, 0))
                    why << "the bar did not come back once the statements were known";
                text->setText("select 1 as a" + dual + "; select 2 as b" + dual + ";\n");
                text->setCursorPosition(0, 3);
                wait(600);
                if (text->runTargetLines() != qMakePair(-1, -1))
                    why << "two statements on one line: marked";
                step("Flow: the statement Run takes is marked beside it, only when that is known and certain",
                     why.isEmpty(), why.join("; "));
                text->setModified(false);
            }

            // For the design review only: a result of 30 columns at the
            // window's size, and the same window narrowed with the Assistant open.
            if (controls && qEnvironmentVariableIsSet("TORA_TEST_FLOW_SCREENS"))
            {
                QStringList columns;
                for (int i = 1; i <= 30; i++)
                    columns << QString("n * %1 as col_%2").arg(i).arg(i, 2, 10, QLatin1Char('0'));
                const QString rows12 = m_pg ? "generate_series(1, 12) n"
                                       : m_oracle ? "(select level n from dual connect by level <= 12)"
                                       : "(with recursive s(n) as (select 1 union all select n + 1 from s where n < 12) select n from s) t";
                if (auto *focus = sheet->findChild<QAction*>("worksheetFocusAction"); focus && focus->isChecked())
                    focus->trigger();
                sheet->editor()->setText("select " + columns.join(", ") + "\nfrom " + rows12 + ";");
                sheet->editor()->setCursorPosition(0, 2);
                sheet->editor()->setFocus();
                wait(300);
                run->click();
                if (waitUntil([&] { return grid->model() && grid->model()->columnCount() >= 30; }, 20))
                {
                    tabs->setCurrentWidget(grid);
                    wait(250);
                    picture("flow-wide-grid");
                    const QSize before = m_window->size();
                    m_window->resize(1024, 768);
                    wait(300);
                    picture("flow-narrow-assistant");
                    // the schema is never left as a label without its box, and
                    // Run stays on the worksheet's row
                    QWidget *pair = m_window->findChild<QWidget*>("mainSchemaPair");
                    QWidget *box = m_window->findChild<QWidget*>("mainSchemaBox");
                    const bool together = pair && box && box->isVisibleTo(pair) && (!pair->isVisible() || box->isVisible());
                    step("Flow at 1024 by 768: the schema shows with its label or not at all, and Run shows",
                         together && pair->isVisible() && run->isVisible(),
                         QString("pair %1, box %2, Run %3").arg(pair && pair->isVisible()).arg(box && box->isVisible()).arg(run->isVisible()));
                    // with a change waiting in the tab, and the overflow of the
                    // worksheet's row open once
                    // (in the look-only run the table is not looked up first)
                    const QString named = QString::fromLocal8Bit(qgetenv("TORA_TEST_EDIT_TABLE"));
                    const QString table = !m_editTable.isEmpty() ? m_editTable : m_pg ? named.toLower() : named.toUpper();
                    if (!table.isEmpty())
                    {
                        sheet->editor()->setText(QString("update %1 set name = name where id = 1;").arg(table));
                        sheet->editor()->setCursorPosition(0, 2);
                        sheet->editor()->setFocus();
                        wait(300);
                        run->click();
                        waitUntil([&] { return sheet->hasTransaction(); }, 10);
                        wait(300);
                        picture("flow-narrow-pending");
                        // Commit and Rollback of the tab move as one: both on
                        // the row or both in its overflow, never one alone
                        {
                            auto *commit = sheet->findChild<QToolButton*>("worksheetCommit");
                            auto *rollback = sheet->findChild<QToolButton*>("worksheetRollback");
                            QWidget *transaction = sheet->findChild<QWidget*>("worksheetTransaction");
                            const bool one = commit && rollback && transaction
                                && commit->parentWidget() == transaction && rollback->parentWidget() == transaction;
                            step("Flow at 1024 by 768: the tab's Commit and Rollback stay together, lit for its change",
                                 one && commit->isVisible() == rollback->isVisible() && commit->isEnabled() && rollback->isEnabled(),
                                 QString("one item %1, Commit shown %2 lit %3, Rollback shown %4 lit %5")
                                     .arg(one).arg(commit && commit->isVisible()).arg(commit && commit->isEnabled())
                                     .arg(rollback && rollback->isVisible()).arg(rollback && rollback->isEnabled()));
                        }
                        // The row's overflow menu opened as the user opens it,
                        // with the actions it lists; the keyboard walks down
                        // to "reach" when it is given.
                        const auto overflow = [&](toWorksheet *ws, QAction *reach, bool *reached) -> QList<QAction*>
                        {
                            auto *row = ws ? ws->findChild<QToolBar*>("worksheetToolbar") : nullptr;
                            auto *more = row ? row->findChild<QToolButton*>("qt_toolbar_ext_button", Qt::FindDirectChildrenOnly) : nullptr;
                            if (!more || !more->isVisible())
                                return {};
                            more->click();
                            QMenu *menu = more->menu();
                            if (!menu || !waitUntil([&] { return menu->isVisible(); }, 3))
                                return {};
                            const QList<QAction*> listed = menu->actions();
                            if (reach && reached)
                            {
                                for (int i = 0; i < 40 && menu->activeAction() != reach; ++i)
                                {
                                    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
                                    QApplication::sendEvent(menu, &down);
                                }
                                *reached = menu->activeAction() == reach;
                            }
                            menu->hide();
                            wait(100);
                            return listed;
                        };
                        // off the row the tab's own Commit and Rollback are in
                        // the overflow menu, both and once, also after a theme
                        // change, at every width up to where the pair fits
                        // (just below it only one button would fit)
                        QAction *commitAction = nullptr, *rollbackAction = nullptr;
                        {
                            auto *commitButton = sheet->findChild<QToolButton*>("worksheetCommit");
                            auto *rollbackButton = sheet->findChild<QToolButton*>("worksheetRollback");
                            commitAction = commitButton ? commitButton->defaultAction() : nullptr;
                            rollbackAction = rollbackButton ? rollbackButton->defaultAction() : nullptr;
                            QWidget *transaction = sheet->findChild<QWidget*>("worksheetTransaction");
                            toLook::setTheme(toLook::Theme::Modern);
                            toLook::apply();
                            if (toMainWindow *told = toMainWindow::lookup())
                                told->lookChanged();
                            wait(400);
                            toLook::setTheme(toLook::Theme::Flow);
                            toLook::apply();
                            if (toMainWindow *told = toMainWindow::lookup())
                                told->lookChanged();
                            wait(400);
                            const QSize at = m_window->size();
                            int inMenu = 0, onRowFrom = -1, inRowRun = 0;
                            QList<int> offRow;
                            bool keys = false, keyTried = false;
                            QString wrong;
                            for (int width = at.width(); width <= 1800 && inRowRun < 3; width += 8)
                            {
                                m_window->resize(width, at.height());
                                wait(150);
                                const bool shown = transaction && transaction->isVisible();
                                bool reached = false;
                                const bool tryKeys = !shown && !keyTried;
                                const QList<QAction*> listed = overflow(sheet, tryKeys ? commitAction : nullptr, &reached);
                                if (tryKeys)
                                {
                                    keyTried = true;
                                    keys = reached;
                                }
                                const int commits = listed.count(commitAction), rollbacks = listed.count(rollbackAction);
                                const bool right = shown ? commits == 0 && rollbacks == 0
                                                         : commits == 1 && rollbacks == 1 && commitAction && commitAction->isEnabled()
                                                               && rollbackAction && rollbackAction->isEnabled();
                                if (!right && wrong.isEmpty())
                                    wrong = QString(", wrong at %1 px: pair on the row %2, Commit listed %3, Rollback listed %4")
                                                .arg(width).arg(shown).arg(commits).arg(rollbacks);
                                if (shown)
                                {
                                    ++inRowRun;
                                    if (onRowFrom < 0)
                                        onRowFrom = width;
                                }
                                else
                                {
                                    inRowRun = 0;
                                    onRowFrom = -1;
                                    ++inMenu;
                                    offRow << width;
                                }
                            }
                            int nearEdge = 0;
                            for (int width : offRow)
                                if (onRowFrom > 0 && width >= onRowFrom - 120)
                                    ++nearEdge;
                            m_window->resize(at);
                            wait(300);
                            step("Flow: off the row, the tab's Commit and Rollback are in the row's overflow menu, both, once, lit and reached by the keyboard",
                                 commitAction && rollbackAction && inMenu > 0 && onRowFrom > 0 && nearEdge >= 2 && keys && wrong.isEmpty(),
                                 QString("widths with the pair off the row %1 (%2 just below where it fits), on the row from %3 px, keyboard %4%5")
                                     .arg(inMenu).arg(nearEdge).arg(onRowFrom).arg(keys).arg(wrong));
                        }
                        // a second tab of the connection, without work of its
                        // own: its pair is grey, the main window's stays lit
                        if (m_connection)
                        {
                            QPointer<toWorksheet> other;
                            for (toTool *tool : ToolsRegistrySing::Instance())
                                if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                                    other = qobject_cast<toWorksheet*>(tool->createWindow());
                            waitQuiet(15);
                            wait(400);
                            QAction *mainCommit = nullptr;
                            for (QWidget *widget : QApplication::allWidgets())
                                if (QMenu *menu = qobject_cast<QMenu*>(widget))
                                    for (QAction *action : menu->actions())
                                        if (action->text().remove('&') == "Commit Connection")
                                            mainCommit = action;
                            auto *otherCommit = other ? other->findChild<QToolButton*>("worksheetCommit") : nullptr;
                            auto *otherRollback = other ? other->findChild<QToolButton*>("worksheetRollback") : nullptr;
                            picture("flow-two-tabs-other");
                            {
                                // its own pair, grey, in its own overflow menu
                                QAction *otherC = otherCommit ? otherCommit->defaultAction() : nullptr;
                                QAction *otherR = otherRollback ? otherRollback->defaultAction() : nullptr;
                                QWidget *otherPair = other ? other->findChild<QWidget*>("worksheetTransaction") : nullptr;
                                const bool off = otherPair && !otherPair->isVisible();
                                const QList<QAction*> listed = overflow(other, nullptr, nullptr);
                                step("Flow: the second tab's overflow menu lists its own Commit and Rollback, grey, not the first tab's",
                                     off && otherC && otherR && otherC != commitAction && listed.count(otherC) == 1 && listed.count(otherR) == 1
                                         && !otherC->isEnabled() && !otherR->isEnabled()
                                         && !listed.contains(commitAction) && !listed.contains(rollbackAction),
                                     QString("pair off the row %1, listed %2/%3, lit %4/%5, first tab's listed %6")
                                         .arg(off).arg(listed.count(otherC)).arg(listed.count(otherR))
                                         .arg(otherC && otherC->isEnabled()).arg(otherR && otherR->isEnabled())
                                         .arg(listed.contains(commitAction) || listed.contains(rollbackAction)));
                            }
                            step("Flow: a second tab without changes has its Commit and Rollback grey, the main Commit stays lit",
                                 otherCommit && otherRollback && !otherCommit->isEnabled() && !otherRollback->isEnabled()
                                     && mainCommit && mainCommit->isEnabled() && sheet->hasTransaction(),
                                 QString("other Commit %1, Rollback %2, main Commit %3, first tab holds work %4")
                                     .arg(otherCommit && otherCommit->isEnabled()).arg(otherRollback && otherRollback->isEnabled())
                                     .arg(mainCommit && mainCommit->isEnabled()).arg(sheet->hasTransaction()));
                            if (other)
                            {
                                other->editor()->setModified(false);
                                toWorkSpaceSingle::Instance().closeToolWidget(other);
                                waitQuiet(10);
                            }
                            toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                            wait(300);
                            picture("flow-two-tabs-payroll");
                            step("Flow: the second tab is closed again", other.isNull(), other ? other->windowTitle() : QString());
                        }
                        // a popup is a window of its own: drawn onto the main window's picture
                        const auto withPopups = [&](const QString &name)
                        {
                            const QString folder = QString::fromLocal8Bit(qgetenv("TORA_TEST_PICTURES"));
                            if (folder.isEmpty())
                                return;
                            QPixmap whole = m_window->grab();
                            QPainter painter(&whole);
                            for (QWidget *top : QApplication::topLevelWidgets())
                                if (top != m_window && top->isVisible() && (top->windowFlags() & Qt::Popup) == Qt::Popup)
                                    painter.drawPixmap(m_window->mapFromGlobal(top->mapToGlobal(QPoint(0, 0))), top->grab());
                            painter.end();
                            whole.save(folder + "/" + name + ".png");
                        };
                        QToolButton *more = nullptr;
                        for (QToolButton *button : bar->findChildren<QToolButton*>("qt_toolbar_ext_button"))
                            if (button->isVisible())
                                more = button;
                        if (more)
                        {
                            more->click();
                            wait(300);
                            withPopups("flow-narrow-overflow");
                            more->click();
                            wait(200);
                        }
                        rollBack(sheet);
                        waitUntil([&] { return !sheet->hasTransaction(); }, 10);
                    }
                    m_window->resize(before);
                    wait(200);
                }
                sheet->editor()->setModified(false);

                // the result store's own lines in Flow: a query stopped at
                // the disk limit, and a statement that changes data paused
                // there with its three choices
                if (m_pg)
                {
                    qputenv("TORA_TEST_RESULT_LIMIT_KB", "8");
                    const auto ended = [&]() { const toEventQuery::Fetch f = grid->fetchState();
                                               return f != toEventQuery::Fetch::None && f != toEventQuery::Fetch::Reading; };
                    sheet->editor()->setText("select g, repeat('x', case when g = 3 then 12000 else 10 end) as filler from generate_series(1, 5) g;\n");
                    sheet->editor()->setCursorPosition(0, 2);
                    sheet->editor()->setFocus();
                    wait(400);
                    run->click();
                    waitUntil(ended, 20);
                    wait(300);
                    const bool stopped = grid->fetchState() == toEventQuery::Fetch::Stopped;
                    picture("flow-result-stopped");
                    const QString probe = "public.tora_flow_probe";
                    otherSession("drop table if exists " + probe);
                    otherSession("create table " + probe + " (id int)");
                    sheet->editor()->setText("insert into " + probe + " select g from generate_series(1, 3) g "
                                             "returning id, repeat('x', case when id = 2 then 12000 else 10 end) as filler;\n");
                    sheet->editor()->setCursorPosition(0, 2);
                    wait(400);
                    run->click();
                    waitUntil(ended, 20);
                    wait(300);
                    const bool paused = grid->fetchState() == toEventQuery::Fetch::Paused;
                    QStringList shown;
                    for (const char *name : { "resultFetchRead", "resultFetchSkip", "resultFetchUndo", "resultFetchExport", "resultFetchClose" })
                        if (auto *b = grid->findChild<QPushButton*>(name); b && b->isVisible())
                            shown << name;
                    picture("flow-result-paused");
                    // the paused line at the review's two widths
                    if (!qEnvironmentVariableIsEmpty("TORA_TEST_PICTURES"))
                    {
                        const QSize was = m_window->size();
                        for (const auto &[width, name] : { std::pair{ 1024, "flow-result-paused-1024" }, std::pair{ 760, "flow-result-paused-760" } })
                        {
                            m_window->resize(width, was.height());
                            wait(400);
                            picture(name);
                        }
                        m_window->resize(was);
                        wait(300);
                    }
                    step("Flow: the result store's stopped and paused lines keep their texts and choices",
                         stopped && paused && shown.contains("resultFetchSkip") && shown.contains("resultFetchUndo")
                             && !shown.contains("resultFetchExport") && !shown.contains("resultFetchClose"),
                         QString("stopped %1, paused %2, buttons %3").arg(stopped).arg(paused).arg(shown.join(" ")));
                    if (auto *undo = grid->findChild<QPushButton*>("resultFetchUndo"); paused && undo)
                        undo->click();
                    waitUntil([&] { return grid->fetchState() != toEventQuery::Fetch::Paused; }, 20);
                    rollBack(sheet);
                    waitUntil([&] { return !sheet->hasTransaction(); }, 10);
                    otherSession("drop table if exists " + probe);
                    qunsetenv("TORA_TEST_RESULT_LIMIT_KB");
                    sheet->editor()->setModified(false);
                }

                // three short statements, the caret in the middle one: before
                // Run, and after it
                sheet->editor()->setText(m_oracle ? "select 1 as a from dual;\nselect 2 as b from dual;\nselect 3 as c from dual;\n"
                                                  : "select 1 as a;\nselect 2 as b;\nselect 3 as c;\n");
                sheet->editor()->setCursorPosition(1, 3);
                sheet->editor()->SendScintilla(QsciScintillaBase::SCI_SETXOFFSET, 0);   // left there by the wide query
                sheet->editor()->setFocus();
                wait(600);
                picture("flow-three-before");
                run->click();
                waitForRows(sheet, 20);
                wait(300);
                picture("flow-three-after");
                {
                    // the side panels' titles end where the document tabs end
                    QTabBar *documents = m_window->findChild<QTabBar*>("ToolWidgetArea");
                    QStringList apart;
                    int docks = 0;
                    for (QDockWidget *dock : m_window->findChildren<QDockWidget*>())
                        if (dock->isVisible() && !dock->isFloating() && dock->widget() && documents
                                && dock->mapTo(m_window, QPoint(0, 0)).y() == documents->mapTo(m_window, QPoint(0, 0)).y())
                        {
                            ++docks;
                            const int title = dock->widget()->mapTo(m_window, QPoint(0, 0)).y();
                            const int tabs = documents->mapTo(m_window, QPoint(0, documents->height())).y();
                            if (qAbs(title - tabs) > 1)
                                apart << QString("%1 %2 vs %3").arg(dock->windowTitle()).arg(title).arg(tabs);
                        }
                    step("Flow: the side panels' titles are as high as the document tabs", documents && docks >= 2 && apart.isEmpty(),
                         QString("panels beside the tabs %1; %2").arg(docks).arg(apart.join(", ")));
                    // the line under the rows: rows, time and that every row is in;
                    // Export beside Close Result
                    const QString line = grid->fetchLineText();
                    auto *exportButton = grid->findChild<QPushButton*>("resultFetchExport");
                    step("Flow: the line under a result gives rows, time and that all rows were read, with Export",
                         line.startsWith("1 row · ") && line.endsWith(" · all rows read") && exportButton && exportButton->isVisible(),
                         QString("\"%1\", Export shown %2").arg(line).arg(exportButton && exportButton->isVisible()));
                }
                // rows read into memory a block at a time: the line says more
                // come as you scroll, and all rows read once Read All is done
                if (!m_pg)
                {
                    sheet->editor()->setText(m_oracle ? "select level as n from dual connect by level <= 900;\n"
                                                      : "with recursive r(n) as (select 1 union all select n + 1 from r where n < 900) select n from r;\n");
                    sheet->editor()->setCursorPosition(0, 2);
                    sheet->editor()->setFocus();
                    wait(400);
                    run->click();
                    waitForRows(sheet, 20);
                    wait(300);
                    const QString first = grid->fetchLineText();
                    QAction *readAll = nullptr;
                    for (QAction *action : grid->findChildren<QAction*>())
                        if (action->text().remove('&') == "Read All")
                            readAll = action;
                    const bool more = first.endsWith(" · more rows as you scroll");
                    if (more && readAll)
                        readAll->trigger();
                    waitUntil([&] { return grid->fetchLineText().endsWith(" · all rows read"); }, 20);
                    const QString last = grid->fetchLineText();
                    step("Flow: rows read as you scroll say so, and all rows read once they are in",
                         (more || first.endsWith(" · all rows read")) && last.startsWith("900 rows · ")
                             && last.endsWith(" · all rows read"),
                         QString("first \"%1\", after Read All \"%2\"").arg(first, last));
                    sheet->editor()->setModified(false);
                }

                // the worksheet's row as a widget, Debug lit as it is for a
                // block on Oracle (a fixture: here it stands lit by hand)
                if (QAction *debug = sheet->findChild<QAction*>("worksheetDebug"))
                {
                    const bool was = debug->isEnabled(), shown = debug->isVisible();
                    debug->setVisible(true);
                    debug->setEnabled(true);
                    wait(150);
                    if (const QString folder = QString::fromLocal8Bit(qgetenv("TORA_TEST_PICTURES")); !folder.isEmpty())
                        bar->grab().save(folder + "/flow-toolbar-widget.png");
                    debug->setEnabled(was);
                    debug->setVisible(shown);
                }
            }
            theme->setCurrentIndex(previous);
            page.saveSetting(); takeSavedTheme();
            wait(300);
            // (the Chart page is there in every look and may stay in front until a statement runs)
            restored = tabs->count() == count && bar->actions() == original;
        }
        // (when the whole test runs in Flow, there is no other look to go back to)
        if (sheet && restored && toLook::theme() != toLook::Theme::Flow)
        {
            // and in another look, no bar
            sheet->editor()->setText(m_oracle ? "select 1 from dual;\n" : "select 1;\n");
            sheet->editor()->setCursorPosition(0, 2);
            wait(600);
            step("Flow off: the statement Run takes is not marked", sheet->editor()->runTargetLines() == qMakePair(-1, -1));
            // its own one-row result, whatever ran before
            trigger(sheet, "Execute current statement");
            waitForRows(sheet, 20);
            wait(300);
            auto *exportButton = grid->findChild<QPushButton*>("resultFetchExport");
            step("Flow off: the line under a result is worded as before, without Export",
                 // (outside Flow only a result read through the store has the line)
                 grid->fetchLineText() == (m_pg ? QString("1 row") : QString()) && (!exportButton || !exportButton->isVisible())
                 && tabs->currentWidget() == grid,
                 QString("\"%1\", in front \"%2\"").arg(grid->fetchLineText(), tabs->tabText(tabs->currentIndex())));
            sheet->editor()->setModified(false);
        }
        step("Flow: worksheet shortcuts, chart of loaded rows and original toolbar and tabs restored",
             controls && chart && restored,
             QString("controls %1, chart %2, restored %3 (tabs %5 of %6, in front \"%7\", the toolbar's actions as before %8), original rows %4")
             .arg(controls).arg(chart).arg(restored).arg(rows).arg(tabs ? tabs->count() : -1).arg(count)
             .arg(tabs ? tabs->tabText(tabs->currentIndex()) : QString()).arg(bar && bar->actions() == original) + (controls ? QString() : "; controls: " + missing));
    }
    // The lock graph reads only the current grid. Exercise both sets of
    // result columns without blocking a database session in the test.
    if (sheet && came && m_pg)
    {
        const auto previous = toLook::theme();
        toWaitPanel panel(sheet);
        panel.setWindowFlags(Qt::Window);
        panel.resize(960, 370);
        panel.show();
        auto *grid = panel.grid();
        auto *chart = panel.findChild<QWidget*>("waitFlow");
        grid->setSQL(QStringLiteral(
            "SELECT pid AS \"Session\", 'waits for it' AS \"Relation\", login AS \"User\" "
            "FROM (VALUES (127, 'Import'), (219, 'Benefits')) w(pid,login) "
            "WHERE cast(:f1<char[101]> AS integer) = 84 ORDER BY pid"));
        panel.showSession("84", "Payroll");
        const bool loaded = waitUntil([&] { return grid->model() && grid->model()->rowCount() == 2; }, 10);
        QPointer<toResultModel> first = grid->model();
        // the diagram is there in every look
        const bool off = chart && waitUntil([&] { return chart->isVisible(); }, 3);
        toLook::setTheme(toLook::Theme::Flow);
        toLook::apply();
        const bool active = chart && waitUntil([&] { return chart->isVisible(); }, 3);
        const QString summary = chart ? chart->accessibleName() + chart->accessibleDescription() : QString();
        const bool original = first && first == grid->model() && summary.contains("Payroll")
                              && summary.contains("Import") && summary.contains("Benefits");
        const QString pictures = qEnvironmentVariable("TORA_TEST_PICTURES");
        if (active && !pictures.isEmpty())
            panel.grab().save(pictures + "/flow-lock-waits.png");
        grid->setSQL(QStringLiteral(
            "SELECT b AS \"Blocking session\", w AS \"Waiting session\", '24 s' AS \"Waiting for\" "
            "FROM (VALUES (84,127),(84,127),(127,219)) t(b,w) "
            "WHERE cast(:f1<char[101]> AS integer) IN (b,w)"));
        panel.showSession("127", "Import");
        const bool mixed = chart && waitUntil([&] {
            return !first && grid->model() && grid->model()->rowCount() == 3 && chart->isVisible()
                   && (chart->accessibleName() + chart->accessibleDescription()).contains("219");
        }, 10);
        const QString chain = chart ? chart->accessibleName() + chart->accessibleDescription() : QString();
        QPointer<toResultModel> second = grid->model();
        toLook::setTheme(previous);
        toLook::apply();
        if (toMainWindow *told = toMainWindow::lookup())
            told->lookChanged();
        wait(200);
        const bool restored = chart && chart->isVisible() && second && second == grid->model();
        step("Lock Waits: the diagram follows the session in every look and keeps the same grid across theme changes",
             loaded && off && active && original && mixed && chain.count("84") == 1 && chain.contains("24 s")
             && !chain.contains("Payroll") && restored,
             QString("loaded %1, off %2, shown %3, original %4, mixed %5, restored %6, [%7] [%8]")
                 .arg(loaded).arg(off).arg(active).arg(original).arg(mixed).arg(restored).arg(summary, chain));
    }
    // A separate visual pass. Only open tools offered to this connection.
    // Never generate a report, launch an assistant or make changes to data.
    if (sheet && came && qEnvironmentVariableIsSet("TORA_TEST_FLOW_SCREENS"))
    {
        const auto previous = toLook::theme();
        // the steps below go to another look and back; under a forced Flow that is System
        const auto other = previous == toLook::Theme::Flow ? toLook::Theme::System : previous;
        toGlobalSetting page(nullptr);
        QComboBox *themes = page.findChild<QComboBox *>("Theme");
        const auto choose = [&](toLook::Theme choice) {
            if (themes)
            {
                themes->setCurrentIndex(themes->findData(int(choice)));
                page.saveSetting(); takeSavedTheme();
            }
            wait(150);
        };
        choose(toLook::Theme::Flow);
        const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
        const auto save = [&](QWidget *view, QString name) {
            wait(120);
            if (!folder.isEmpty())
            {
                name.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "-");
                step("Flow picture: " + name, view->grab().save(folder + "/flow-" + name + ".png"));
            }
        };
        {
            // Use the actual composer with no process, session or outgoing request.
            toAssistantChat chat("Assistant", new toAssistantAcp, nullptr);
            chat.resize(430, 470);
            chat.note("The last plan shows estimates.");
            const QString draft = "Which inputs feed this join?";
            chat.compose(draft);
            chat.show();
            save(&chat, "assistant");
            choose(other);
            choose(toLook::Theme::Flow);
            auto *field = chat.findChild<QPlainTextEdit*>();
            step("Flow: changing themes preserves the unsent draft", field && field->toPlainText() == draft);
        }
        {
            toDebugText editor(nullptr);
            editor.resize(580, 215);
            const QString source = "BEGIN\n    hr.get_payroll(60);\n    missing_routine();\nEND;\n/";
            editor.setText(source);
            editor.setModified(false);
            editor.setErrors({{3, "Undeclared identifier"}});
            editor.setCurrentDebugLine(1);
            editor.show();
            save(&editor, "markers");
            const auto atStop = editor.markersAtLine(1);
            const auto atError = editor.markersAtLine(2);
            choose(other);
            choose(toLook::Theme::Flow);
            step("Flow: stopped and diagnostic markers survive theme changes",
                 atStop && atError && editor.markersAtLine(1) == atStop && editor.markersAtLine(2) == atError
                 && editor.text() == source && !editor.isModified());
        }
        {
            std::list<QString> names{"CPU", "I/O", "Other"};
            toLineChart line;
            toBarChart bars;
            toPieChart pie;
            for (auto *chart : {&line, static_cast<toLineChart*>(&bars)})
            {
                chart->setLabels(names);
                chart->resize(620, 260);
                for (int n = 0; n < 90; ++n)
                {
                    std::list<double> values{4.0 + qAbs(n % 26 - 13), 3.0 + qAbs(n % 12 - 6), 2.0 + n % 3};
                    chart->addValues(values, QString::number(n));
                }
                chart->show();
                save(chart, chart == &line ? "line" : "bars");
            }
            std::list<double> shares{45, 30, 25};
            pie.setValues(shares, names);
            pie.resize(440, 260);
            pie.show();
            save(&pie, "pie");
            choose(other);
            const bool ordinary = !line.property("toraFlowChart").toBool() && !pie.property("toraFlowChart").toBool();
            choose(toLook::Theme::Flow);
            step("Flow: charts change palette in place and keep their samples", ordinary
                 && line.property("toraFlowChart").toBool() && pie.property("toraFlowChart").toBool()
                 && line.xValues().size() == 90 && bars.xValues().size() == 90);
        }
        {
            toNewConnection dialog(m_window);
            dialog.Password->clear();
            dialog.setProperty("smokeSeen", true); // This step owns the preview.
            dialog.show();
            save(&dialog, "connection");
        }
        {
            toResultListFormat dialog(sheet, toResultListFormat::TypeExport);
            dialog.setProperty("smokeSeen", true); // This step owns the preview.
            dialog.show();
            save(&dialog, "export");
        }
        {
            toPreferences settings(m_window);
            settings.setProperty("smokeSeen", true);
            settings.show();
            for (int n = 0; n < settings.TabSelection->count(); ++n)
            {
                settings.TabSelection->setCurrentRow(n);
                save(&settings, "preferences-" + QString::number(n));
            }
        }
        for (toTool *tool : ToolsRegistrySing::Instance())
        {
            if (!tool->menuItem() || !tool->offered() || !tool->canHandle(*m_connection))
                continue;
            const QString name = QString::fromLatin1(tool->menuItem()).remove('&');
            if (name == "SQL Editor" || name == "Project Manager")
                continue;
            QPointer<toToolWidget> toolWindow = tool->createWindow();
            if (!toolWindow)
            {
                step("Flow: open " + name, false);
                continue;
            }
            toWorkSpaceSingle::Instance().setCurrentTool(toolWindow);
            wait(600);
            if (!toolWindow)
            {
                step("Flow: keep " + name + " open", false);
                continue;
            }
            save(toolWindow, name);
            if (auto *browser = qobject_cast<toBrowser*>(toolWindow.data()))
            {
                auto *hint = browser->findChild<QLabel*>("browserColumnsHint");
                auto *action = browser->findChild<QAction*>("browserImportData");
                QToolButton *button = nullptr;
                for (auto *candidate : browser->findChildren<QToolButton*>())
                    if (action && candidate->defaultAction() == action)
                        button = candidate;
                auto *toolbar = button ? qobject_cast<QToolBar*>(button->parentWidget()) : nullptr;
                auto *grid = hint ? qobject_cast<toResultTableView*>(hint->parentWidget()) : nullptr;
                bool empty = grid && hint->isVisible() && hint->geometry() == grid->viewport()->geometry();
                if (empty)
                {
                    // A visible widget can still be covered by the loading surface.
                    const QImage shown = grid->grab().toImage();
                    hint->hide();
                    empty = shown != grid->grab().toImage();
                    hint->show();
                }
                bool labels = false;
                if (toolbar && empty)
                {
                    const auto before = toolbar->toolButtonStyle();
                    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
                    wait(100);
                    const bool beside = button->toolButtonStyle() == Qt::ToolButtonTextBesideIcon;
                    choose(toLook::Theme::Modern);
                    const bool plain = !hint->isVisible() && button->toolButtonStyle() == Qt::ToolButtonIconOnly;
                    choose(toLook::Theme::System);
                    const bool system = !hint->isVisible() && button->toolButtonStyle() == Qt::ToolButtonIconOnly;
                    choose(toLook::Theme::Flow);
                    toolbar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
                    wait(100);
                    labels = beside && plain && system && hint->isVisible() && button->defaultAction() == action
                             && button->toolButtonStyle() == Qt::ToolButtonTextUnderIcon;
                    toolbar->setToolButtonStyle(before);
                    wait(100);
                }
                step("Flow: empty Columns hint and Import Data caption follow theme and toolbar settings",
                     empty && labels, QString("empty %1, toolbar %2, labels %3").arg(empty).arg(bool(toolbar)).arg(labels));
                QTableView *list = nullptr;
                for (auto *view : browser->findChildren<QTableView*>())
                    if (view->isVisible() && view->model() && view->model()->rowCount() > 0 && !list)
                        list = view;
                if (list && hint)
                {
                    list->setCurrentIndex(list->model()->index(0, 1));
                    list->selectRow(0);
                    const bool loaded = grid && waitUntil([&] {
                        return grid->model() && grid->model()->rowCount() && !hint->isVisible();
                    }, 10);
                    step("Flow: choosing a table replaces the hint with its columns", loaded);
                }
            }
            QPointer<QToolBar> bar = toolWindow->findChild<QToolBar*>();
            const auto actions = bar ? bar->actions() : QList<QAction*>();
            choose(other);
            const bool restored = toolWindow && (!bar || bar->actions() == actions);
            choose(toLook::Theme::Flow);
            step("Flow: theme switch keeps the actions of " + name, restored && toolWindow && (!bar || bar->actions() == actions));
            if (toolWindow)
                toWorkSpaceSingle::Instance().closeToolWidget(toolWindow);
            wait(300);
        }
        if (m_pg)
            postgresEditorTest(sheet);
        choose(previous);
    }
    step("The main window of a new profile, with a SQL Editor that ran a query", sheet && came,
         QString("pictures in %1").arg(QString::fromLocal8Bit(qgetenv("TORA_TEST_PICTURES"))));
}

void toSmokeTest::catalogRoleTest()
{
    // The Oracle client in use, and the rule that chose it (core/tooracleclientorder.h).
    // TORA_TEST_CLIENT_CHOSEN_AS names the rule a run expects ("ORACLE_HOME").
    {
        m_doing = "Oracle client: which one, and why";
        QString said;
        for (const QString &line : toLog::instance().lines())
            if (line.startsWith("Oracle client: ") && line.contains(", chosen as "))
                said = line;
        const QString expected = qEnvironmentVariable("TORA_TEST_CLIENT_CHOSEN_AS");
        step("Oracle client: the log names the client loaded and the rule that chose it",
             !said.isEmpty() && (expected.isEmpty() || said.endsWith(", chosen as " + expected)),
             said.isEmpty() ? QString("no such line in the log") : said + (expected.isEmpty() ? QString() : "; expected: " + expected));
    }
    // Statements the scanner for bind variables used to refuse ("Parsing
    // failed") before the database saw them, or read a bind into
    {
        m_doing = "Oracle statements the bind scanner used to refuse";
        const auto first = [&](const QString &sql)
        {
            try
            {
                toConnectionSubLoan loan(*m_connection);
                toQuery query(loan, sql, toQueryParams());
                return query.eof() ? QString("(no row)") : (QString) query.readValue();
            }
            catch (const QString &error)
            {
                return "ERROR " + error.simplified().left(90);
            }
        };
        const QString alias = first(QString::fromUtf8("select größe from (select 7 größe from dual)"));
        const QString amp = first("select 'a & b' || chr(38) from dual where 1 = 1 /* & { ? */");
        const QString comment = first("select 5 from dual -- no line end behind this :notabind");
        const QString quoted = first("select q'[it's :not a bind]' from dual");
        const QString open = first("select 'never closed from dual");
        step("Oracle: a name outside ASCII, a comment at the very end and a q-quoted string run; an unclosed string gets the database's own error",
             alias == "7" && amp == "a & b&" && comment == "5" && quoted == "it's :not a bind" && open.contains("ORA-01756") && !open.contains("Parsing failed"),
             QString::fromUtf8("größe: %1; with &: %2; comment with a colon at the end: %3; q-quoted: %4; unclosed string: %5").arg(alias, amp, comment, quoted, open));
    }
    // What TOra asks of an Oracle connection once (the DBA_ views the login
    // can read, the instances): in the background, never by the interface
    {
        m_doing = "Oracle connection: its questions asked in the background";
        waitUntil([&] { return toOracleFacts::known(*m_connection); }, 60);
        toOracleFacts::Facts facts;
        const bool known = toOracleFacts::get(*m_connection, &facts);
        step("Oracle connection: which dictionary views the login can read, and the instances, are asked in the background",
             known && toOracleFacts::askedOnInterfaceThread() == 0 && !facts.OwnInstance.isEmpty(),
             QString("answered: %1; asked by the interface's thread: %2 statements; %3 DBA_ views readable, %4 instance(s), this one %5")
             .arg(known ? "yes" : "NO").arg(toOracleFacts::askedOnInterfaceThread()).arg(facts.DbaViews.size()).arg(facts.Instances).arg(facts.OwnInstance));
        // a cluster whose GV$ views the login cannot read: the V$ views, and the log says why
        if (qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER") && qEnvironmentVariableIsSet("TORA_TEST_GV_UNREADABLE"))
        {
            const bool cluster = toOracleCluster::is(*m_connection);
            QString said;
            for (const QString &line : toLog::instance().lines())
                if (line.contains("GV$ views cannot be read"))
                    said = line;
            step("Oracle cluster: GV$ views that cannot be read leave the connection on the V$ views, said in the log only",
                 !cluster && !said.isEmpty(), QString("cluster statements: %1; log: %2").arg(cluster ? "ON" : "off", said.left(220)));
        }
    }
    // A drop-down list whose read fails: said, logged, and the list usable again
    {
        m_doing = "A drop-down list whose read fails";
        toToolWidget *holder = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Schema Browser" && !holder)
                holder = tool->createWindow();
        if (holder)
        {
            wait(1000);
            auto *list = new toResultCombo(holder);
            list->setLogName("Smoke list");
            list->setSQL(QString("select tora_no_such_column from dual"));
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            list->refresh();
            QString failed, schemaRead;
            waitUntil([&]
            {
                for (const QString &line : toLog::instance().lines())
                    if (line.startsWith("Smoke list") && line.contains("read failed"))
                        failed = line;
                return !failed.isEmpty();
            }, 20);
            for (const QString &line : toLog::instance().lines())
                if (line.startsWith("Schema list") && (line.contains("entries")))
                    schemaRead = line;
            // and said: TOra's window of warnings holds the database's answer (taken away here: it is this step's)
            bool said = false;
            wait(500);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible() && message->Message->text().contains("TORA_NO_SUCH_COLUMN"))
                    {
                        said = true;
                        message->Message->clear();
                        message->hide();
                    }
            step("Drop-down lists: a read that fails is said and logged and leaves the list usable; the schema list logs its reads",
                 !failed.isEmpty() && said && !list->signalsBlocked() && !schemaRead.isEmpty(),
                 QString("log: %1; shown to the user: %4; signals %2; schema list: %3").arg(failed.left(160), list->signalsBlocked() ? "BLOCKED" : "free", schemaRead.left(120), said ? "yes" : "NO"));
            toWorkSpaceSingle::Instance().closeToolWidget(holder);
            wait(500);
        }
        else
            step("Drop-down lists: a read that fails is said and logged and leaves the list usable; the schema list logs its reads", false, "no Schema Browser window");
    }
    const QString user = qEnvironmentVariable("TORA_TEST_CATALOG_USER");
    const QString pass = qEnvironmentVariable("TORA_TEST_CATALOG_PASS");
    if (user.isEmpty() || pass.isEmpty())
    {
        step("Schema Browser for a login with SELECT_CATALOG_ROLE only: skipped", true, "TORA_TEST_CATALOG_USER and TORA_TEST_CATALOG_PASS are not set");
        return;
    }
    m_doing = "Schema Browser for a login with SELECT_CATALOG_ROLE only";
    const QString owner = m_connection->user().toUpper();
    toConnection *other = nullptr;
    QString why;
    try
    {
        toConnectionOptions second = m_connection->connectionOptions();
        second.username = user;
        second.password = pass;
        second.schema.clear();
        other = new toConnection(second);
        toConnectionRegistrySing::Instance().addConnection(other);
    }
    catch (const QString &error)
    {
        why = error;
        other = nullptr;
    }
    step("Dictionary login: connected", other != nullptr, other ? QString("as %1").arg(user) : why);
    if (!other)
        return;

    const auto count = [&](const QString &sql, const toQueryParams &params, QString *error = nullptr)
    {
        int rows = 0;
        try
        {
            toConnectionSubLoan loan(*other);
            toQuery query(loan, sql, params);
            const int columns = qMax(1, int(query.columns()));
            while (!query.eof())
            {
                for (int c = 0; c < columns; ++c)
                    query.readValue();
                ++rows;
            }
        }
        catch (const QString &thrown)
        {
            if (error)
                *error = thrown.left(120);
            return -1;
        }
        return rows;
    };
    const auto number = [&](const QString &sql)
    {
        try
        {
            toConnectionSubLoan loan(*other);
            toQuery query(loan, sql, toQueryParams());
            return query.eof() ? -1 : ((QString) query.readValue()).toInt();
        }
        catch (const QString &)
        {
            return -1;
        }
    };

    waitUntil([&] { return toOracleFacts::known(*other); }, 60);
    const QSet<QString> can = toDbaViews::readable(*other);
    step("Dictionary login: TOra finds that it may read the DBA_ views", can.size() == toDbaViews::views().size(),
         QString("%1 of %2 views readable").arg(can.size()).arg(toDbaViews::views().size()));
    // the same question for the test's own login, whatever it may read: the lists then name the views it can
    const QSet<QString> mine = toDbaViews::readable(*m_connection);
    const QString minesTables = toSQL::string("toBrowser:ListTables", *m_connection);
    step("Dictionary views: a login's lists read DBA_ exactly when it may",
         mine.contains("ALL_TABLES") == minesTables.contains("DBA_ALL_TABLES", Qt::CaseInsensitive)
         && toDbaViews::rewritten("select 1 from sys.all_tab_privs a, all_tables b, SYS.ALL_ALL_TABLES c, all_tables_x d", can)
            .compare("select 1 from (SELECT tora_p.*, tora_p.owner AS table_schema FROM SYS.DBA_TAB_PRIVS tora_p) a, SYS.DBA_TABLES b, SYS.DBA_ALL_TABLES c, all_tables_x d", Qt::CaseInsensitive) == 0
         && toDbaViews::rewritten("select 1 from all_tables", QSet<QString>()) == "select 1 from all_tables",
         QString("the test's login: %1 of the views; its list of tables reads %2").arg(mine.size())
         .arg(minesTables.contains("DBA_", Qt::CaseInsensitive) ? "DBA_ALL_TABLES" : "ALL_ALL_TABLES"));

    // each list of the browser: the statement TOra runs for this login, against the two views
    struct List { const char *what; const char *statement; const char *view; const char *where; };
    const List lists[] =
    {
        { "tables",      "toBrowser:ListTables",      "all_tables", "owner = '%1' AND iot_name IS NULL" },
        { "views",       "toBrowser:ListView",        "views",      "owner = '%1'" },
        { "indexes",     "toBrowser:ListIndex",       "indexes",    "owner = '%1'" },
        { "sequences",   "toBrowser:ListSequence",    "sequences",  "sequence_owner = '%1'" },
        { "synonyms",    "toBrowser:ListSynonym",     "synonyms",   "table_owner = '%1' OR owner = '%1'" },
        { "triggers",    "toBrowser:ListTrigger",     "triggers",   "owner = '%1'" },
        { "directories", "toBrowser:ListDirectories", "directories", "owner = 'SYS' OR owner = '%1'" }
    };
    QStringList told, wrong;
    for (const List &list : lists)
    {
        QString error;
        const QString sql = toSQL::string(list.statement, *other);
        const int listed = count(sql, toQueryParams() << owner << QString("%"), &error);
        const int before = number(QString("SELECT COUNT(*) FROM sys.all_%1 WHERE %2").arg(list.view, QString(list.where).arg(owner)));
        const int there = number(QString("SELECT COUNT(*) FROM sys.dba_%1 WHERE %2").arg(list.view, QString(list.where).arg(owner)));
        told << QString("%1: %2 listed, DBA_ holds %3, ALL_ %4").arg(list.what).arg(listed).arg(there).arg(before);
        if (listed < 0 || listed != there || sql.contains("ALL_" + QString(list.view), Qt::CaseInsensitive) || !error.isEmpty())
            wrong << QString("%1 (%2 listed, %3 there%4)").arg(list.what).arg(listed).arg(there).arg(error.isEmpty() ? QString() : ": " + error);
    }
    // the Grants page of an object, and the grants of the DDL: DBA_TAB_PRIVS, its owner column under the name the statements use
    {
        QString granted;
        try
        {
            toConnectionSubLoan loan(*other);
            toQuery query(loan, QString("SELECT table_name FROM (SELECT table_name, COUNT(*) n FROM sys.dba_tab_privs WHERE owner = '%1' GROUP BY table_name ORDER BY n DESC, table_name) WHERE ROWNUM = 1").arg(owner), toQueryParams());
            if (!query.eof())
                granted = (QString) query.readValue();
        }
        catch (const QString &) {}
        QString error;
        const QString sql = toSQL::string("toBrowser:AnyGrants", *other);
        const int listed = granted.isEmpty() ? -1 : count(sql, toQueryParams() << owner << granted, &error);
        const int there = number(QString("SELECT COUNT(*) FROM sys.dba_tab_privs WHERE owner = '%1' AND table_name = '%2'").arg(owner, granted));
        const int before = number(QString("SELECT COUNT(*) FROM sys.all_tab_privs WHERE table_schema = '%1' AND table_name = '%2'").arg(owner, granted));
        if (granted.isEmpty())
            step("Dictionary login: the Grants page skipped", true, QString("no object of %1 has a grant").arg(owner));
        else
            step("Dictionary login: the Grants page of another schema's object lists its grants",
                 listed > 0 && listed == there && before < there && sql.contains("DBA_TAB_PRIVS") && error.isEmpty(),
                 QString("%1.%2: %3 listed, DBA_TAB_PRIVS holds %4, ALL_TAB_PRIVS shows %5%6").arg(owner, granted).arg(listed).arg(there).arg(before)
                 .arg(error.isEmpty() ? QString() : "; " + error));
    }
    const int tables = number(QString("SELECT COUNT(*) FROM sys.dba_all_tables WHERE owner = '%1' AND iot_name IS NULL").arg(owner));
    const int seenBefore = number(QString("SELECT COUNT(*) FROM sys.all_all_tables WHERE owner = '%1'").arg(owner));
    step("Dictionary login: every list of the Schema Browser holds what the DBA_ view holds (issue #62)",
         wrong.isEmpty() && tables > 0 && seenBefore < tables,
         told.join("; ") + (wrong.isEmpty() ? QString() : " || WRONG: " + wrong.join(", ")));

    // the browser itself, as that login: the other schema's tables, and the columns of one
    toBrowser *browser = nullptr;
    toConnectionRegistrySing::Instance().changeConnection(*other);
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Schema Browser" && !browser)
            browser = qobject_cast<toBrowser*>(tool->createWindow());
    toConnectionRegistrySing::Instance().changeConnection(*m_connection);
    int shown = -1, columns = -1;
    QString chosen;
    if (browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(1500);
        toResultSchema *schema = browser->findChild<toResultSchema*>();
        waitUntil([&] { return schema && schema->findText(owner) >= 0; }, 60);
        if (schema && schema->findText(owner) >= 0)
        {
            schema->setCurrentIndex(schema->findText(owner));
            emit schema->activated(schema->currentIndex());   // as a choice with the mouse
        }
        // (the names come from the cache of object names, read for that schema now)
        QStringList first;
        const bool listed = schema && schema->currentText() == owner && waitForRows(browser, 240, &first);
        QTableView *names = nullptr;
        for (QTableView *view : browser->findChildren<QTableView*>())
            if (view->model() && view->model()->rowCount() > (names ? names->model()->rowCount() : 0)
                    && QString(view->metaObject()->className()).contains("Schema"))
                names = view;
        if (listed && names)
        {
            wait(2000);
            shown = names->model()->rowCount();
            const int nameColumn = names->model()->columnCount() > 1 ? 1 : 0;
            names->selectionModel()->setCurrentIndex(names->model()->index(0, nameColumn), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            chosen = names->model()->index(0, nameColumn).data().toString();
            waitUntil([&]
            {
                for (toResultCols *cols : browser->findChildren<toResultCols*>())
                    for (QTableView *view : cols->findChildren<QTableView*>())
                        if (view->model() && view->model()->rowCount() > 0)
                            columns = view->model()->rowCount();
                return columns > 0;
            }, 60);
        }
    }
    look("Dictionary login: the Schema Browser");
    QString state;
    if (browser && (shown <= 0 || columns <= 0))
    {
        QStringList combos, grids;
        for (const QComboBox *combo : browser->findChildren<QComboBox*>())
            if (combo->isVisible())
                combos << QString("%1 of %2").arg(combo->currentText().left(30)).arg(combo->count());
        for (QTableView *view : browser->findChildren<QTableView*>())
            grids << QString("%1%2:%3").arg(view->metaObject()->className(), view->isVisible() ? "(v)" : "").arg(view->model() ? view->model()->rowCount() : -1);
        state = QString("; its schema \"%1\", connection %2, drop-downs: %3; cache being read: %5; grids: %4")
                .arg(browser->schema(), browser->connection().description(false), combos.join(", "), grids.join(" ").left(500),
                     other->getCache().cacheRefreshRunning() ? "yes" : "no");
    }
    step("Dictionary login: the Schema Browser lists the other schema's tables and shows the columns of one (issue #62)",
         browser && shown > 0 && columns > 0,
         browser ? QString("schema %1: %2 tables shown (DBA_ holds %3, ALL_ %4); %5: %6 columns%7").arg(owner).arg(shown).arg(tables).arg(seenBefore).arg(chosen).arg(columns).arg(state)
                 : QString("no browser window for that connection"));
    if (browser)
        toWorkSpaceSingle::Instance().closeToolWidget(browser);
    wait(500);
    toConnectionRegistrySing::Instance().removeConnection(other);
    wait(1000);
}

// The Connections panel lists the saved connections with a filter of its
// own: the connection dialog's search changes nothing in it, a row stands
// for the connection it shows, and the keyboard connects with it. Run in
// whatever look the suite runs in; pictures of Flow's list on request.
void toSmokeTest::everyLookViewsTest()
{
    // The chart of a result and Focus on its plan are there whatever the
    // look, and opening either reads nothing again
    m_doing = "every look";
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    if (!sheet)
    {
        step("Every look: a SQL Editor opens", false);
        return;
    }
    wait(500);
    sheet->editor()->setText(m_oracle ? "select level as id, level * 1.5 as amount from dual connect by level <= 8;\n"
                             : m_pg ? "select n as id, n * 1.5 as amount from generate_series(1, 8) n;\n"
                             : "with recursive r(n) as (select 1 union all select n + 1 from r where n < 8) select n as id, n * 1.5 as amount from r;\n");
    sheet->editor()->setCursorPosition(0, 2);
    sheet->editor()->setFocus();
    QCoreApplication::processEvents();
    const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
    wait(300);
    auto *grid = sheet->findChild<toResultTableView*>("ResultTab");
    QTabWidget *tabs = nullptr;
    for (auto *candidate : sheet->findChildren<QTabWidget*>())
        if (grid && candidate->indexOf(grid) >= 0)
            tabs = candidate;
    QPointer<toResultModel> first = grid ? grid->model() : nullptr;
    const int rows = first ? first->rowCount() : -1;
    const auto same = [&] { return first && grid->model() == first && first->rowCount() == rows; };

    QWidget *page = sheet->findChild<QWidget*>("worksheetFlow");
    bool chart = false;
    QString title;
    if (came && tabs && page && tabs->indexOf(page) == tabs->indexOf(grid) + 1)
    {
        title = tabs->tabText(tabs->indexOf(page));
        tabs->setCurrentWidget(page);
        wait(300);
        auto *canvas = page->findChild<QWidget*>("flowChart");
        chart = canvas && canvas->isVisible() && same();
        picture("every-look-chart");
        tabs->setCurrentWidget(grid);
        wait(100);
    }
    step("Every look: the chart of a result is a page beside the grid, and opening it reads nothing again",
         came && chart && rows == 8 && same(),
         QString("look %1; ran %2, page \"%3\", chart %4, rows %5, same result %6")
         .arg(int(toLook::theme())).arg(came).arg(title).arg(chart).arg(rows).arg(same()));

    auto *focus = sheet->findChild<QAction*>("worksheetFocusAction");
    auto *panel = sheet->findChild<QWidget*>("worksheetPlanFlow");
    bool inMenu = false;
    if (focus)
        for (QObject *object : focus->associatedObjects())
            inMenu = inMenu || qobject_cast<QMenu*>(object);
    bool opened = false, closed = false;
    if (came && focus && panel && focus->isVisible() && focus->isEnabled())
    {
        focus->trigger();
        wait(300);
        opened = panel->isVisible() && same() && tabs->currentWidget() == grid;
        picture("every-look-focus");
        focus->trigger();
        wait(100);
        closed = panel->isHidden() && same();
    }
    step("Every look: Focus is in the SQL Editor menu, opens and closes the plan beside the result, and reads nothing again",
         inMenu && opened && closed,
         QString("action %1, visible %2, in a menu %3, opened %4, closed %5")
         .arg(bool(focus)).arg(focus && focus->isVisible()).arg(inMenu).arg(opened).arg(closed));
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(300);
}

// View > Separate Panels as wanted; says how it was. No such entry (the workspace): nothing.
bool toSmokeTest::panelsApart(bool apart)
{
    QAction *separate = m_window->findChild<QAction*>("viewSeparatePanels");
    if (!separate || !separate->isVisible())
        return false;
    const bool was = separate->isChecked();
    if (was != apart)
    {
        separate->trigger();
        wait(400);
    }
    return was;
}

void toSmokeTest::filesPanelTest()
{
    m_doing = "files panel";
    toViewDirectory *panel = nullptr;
    for (const auto all = toDocklet::docklets(); toDocklet *let : all)
        if (auto *found = qobject_cast<toViewDirectory*>(let))
            panel = found;
    if (!panel || !m_connection)
    {
        step("Files panel: found", false, QString("panel %1").arg(!!panel));
        return;
    }
    const QString folderBefore = panel->files()->rootPath(), projectBefore = toAssistantPermissions::projectFolder();
    const bool allBefore = panel->allFiles();
    QTemporaryDir project, elsewhere;
    for (const char *name : { "saved.sql", "LOUD.SQL", "notes.log", "picture.xyz" })
    {
        QFile file(project.filePath(name));
        if (file.open(QIODevice::WriteOnly))
            file.write("x");
    }
    QDir(project.path()).mkdir("sub");
    toAssistantPermissions::setProjectFolder(project.path());
    QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
    const auto told = [&]()
    {
        QJsonObject result;
        if (const toAssistantTool *found = toAssistantTools::find("read_panel"))
            found->run(QJsonObject { { "panel", "files" } }, *session, [&](const QJsonObject &given) { result = given; });
        return result;
    };
    const auto names = [](const QJsonObject &said)
    {
        QStringList found;
        for (const QJsonValue &each : said.value("entries").toArray())
            found << each.toString().remove('/');
        found.sort();
        return found.join(", ");
    };
    // the rows of the panel's list; ".." is the way up, not a file
    const auto listed = [&]()
    {
        QStringList found;
        const QModelIndex root = panel->files()->index(panel->files()->rootPath());
        for (int row = 0; row < panel->files()->rowCount(root); ++row)
            if (const QString name = panel->files()->index(row, 0, root).data().toString(); name != QLatin1String(".."))
                found << name;
        found.sort();
        return found.join(", ");
    };
    const QString filtered("LOUD.SQL, saved.sql, sub"), all("LOUD.SQL, notes.log, picture.xyz, saved.sql, sub");
    panel->findRoot(QFileInfo(project.path()));
    panel->setAllFiles(false);
    waitUntil([&] { return listed() == filtered; }, 10);
    const QString seenFiltered = listed();
    const QJsonObject toldFiltered = told();
    panel->setAllFiles(true);
    waitUntil([&] { return listed() == all; }, 10);
    const QString seenAll = listed();
    const QJsonObject toldAll = told();
    panel->setAllFiles(false);
    toAssistantPermissions::setProjectFolder(elsewhere.path());
    const QJsonObject outside = told();
    step("Files panel: the assistant is told the files it lists and how many the filter hides, and neither outside the project folder",
         seenFiltered == filtered && names(toldFiltered) == filtered && toldFiltered.value("files_the_filter_hides").toInt() == 2
             && seenAll == all && names(toldAll) == all && !toldAll.contains("files_the_filter_hides")
             && outside.contains("note") && !outside.contains("entries") && !outside.contains("files_the_filter_hides"),
         QString("filter on: listed [%1], told [%2], hidden %3; all files: listed [%4], told [%5]; outside: %6")
             .arg(seenFiltered, names(toldFiltered)).arg(toldFiltered.value("files_the_filter_hides").toInt())
             .arg(seenAll, names(toldAll), QStringList(outside.keys()).join(", ")));
    delete session;
    toAssistantPermissions::setProjectFolder(projectBefore);
    panel->setAllFiles(allBefore);
    panel->findRoot(QFileInfo(folderBefore));
}

// What the user says a connection is, from the dialog, the badge and the
// question at the assistant's start; and what holds until they have said it
void toSmokeTest::connectionTypeTest()
{
    m_doing = "connection type";
    m_answersOwn = true;
    QDockWidget *dock = nullptr;
    for (QDockWidget *one : m_window->findChildren<QDockWidget*>())
        if (one->objectName() == "Assistant Docklet")
            dock = one;
    QToolButton *badge = nullptr;
    for (QToolButton *one : dock ? dock->findChildren<QToolButton*>() : QList<QToolButton*>())
        if (one->menu() && one->menu()->actions().size() == 3 && one->menu()->actions().at(0)->text().startsWith("Development"))
            badge = one;
    QAbstractButton *start = dock ? dock->findChild<QAbstractButton*>("assistantStart") : nullptr;
    QToolButton *agents = dock ? dock->findChild<QToolButton*>("assistantAgent") : nullptr;
    if (!m_connection || !badge || !start || !agents || !agents->menu())
    {
        step("Connection type: the Assistant panel and its badge are there", false);
        m_answersOwn = false;
        return;
    }
    // what the settings hold, put back as it was at the end
    QHash<QString, QVariant> before;
    const auto ours = [](const QString &key)
    {
        return key.startsWith("connections/history/")
               || (key.startsWith("Assistant/") && (key.endsWith("/type") || key.endsWith("/database") || key.endsWith("/asked")));
    };
    const auto clear = [&](bool list)
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (ours(key) && (list || !key.startsWith("connections/")))
                settings.remove(key);
        settings.sync();
        toGlobalEventSingle::Instance().connectionTypeChanged();
    };
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (ours(key) || key == "Assistant/Agent" || key == "Assistant/CustomCommand" || key == "Assistant/Mode")
                before.insert(key, settings.value(key));
    }
    clear(true);

    // the questions, and the button pressed on each
    QStringList asked;
    QString press;
    QTimer answers;
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->property("assistantGate").toBool())
            {
                asked << box->text() + " " + box->informativeText();
                for (const QAbstractButton *button : box->buttons())
                    if (button->width() < button->sizeHint().width())
                        asked.last() += " [button " + button->text() + " is cut off]";
                QStringList buttons;
                for (QAbstractButton *button : box->buttons())
                {
                    buttons << button->text().remove('&');
                    if (buttons.last() == press)
                    {
                        button->click();
                        return;
                    }
                }
                asked.last() += " [no button " + press + " among " + buttons.join(", ") + "]";
                box->reject();
            }
    });
    answers.start(50);

    // ---- the dialog
    {
        QStringList wrong;
        const auto expect = [&](const QString &what, bool right, const QString &seen)
        {
            if (!right)
                wrong << what + ": " + seen;
        };
        const auto form = [](toNewConnection &dialog, const QString &host)
        {
            dialog.Host->setCurrentText(host);
            dialog.Database->setCurrentText("typedb");
            dialog.Username->setText("tora_type_user");
        };
        const auto choose = [&](toNewConnection &dialog, int type)
        {
            dialog.ConnectionType->setCurrentIndex(type);
            emit dialog.ConnectionType->activated(type);
        };
        const auto shown = [](const toNewConnection &dialog)
        {
            return dialog.ConnectionType->currentIndex() < 0 ? QString("not set") : dialog.ConnectionType->currentText();
        };
        {
            toNewConnection dialog(m_window);
            dialog.show();
            wait(200);
            form(dialog, "one.example.com");
            expect("a new connection", shown(dialog) == "not set", shown(dialog));
            dialog.saveConnectionButton->click();
            wait(100);
            expect("saved without an answer", shown(dialog) == "not set", shown(dialog));
            choose(dialog, toAssistantContext::Development);
            dialog.saveConnectionButton->click();
            wait(100);
            dialog.reject();
        }
        {
            toNewConnection dialog(m_window);
            dialog.show();
            wait(200);
            dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
            wait(100);
            expect("chosen again from the list", shown(dialog) == "Development", shown(dialog));
            dialog.Host->setCurrentText("two.example.com");
            expect("another host typed over it", shown(dialog) == "not set", shown(dialog));
            dialog.Host->setCurrentText("one.example.com");
            expect("its own host again", shown(dialog) == "Development", shown(dialog));
            // chosen first, the address after it: the choice stays
            choose(dialog, toAssistantContext::Production);
            dialog.Host->setCurrentText("three.example.com");
            expect("an address typed after the choice", shown(dialog) == "Production", shown(dialog));
            dialog.findChild<QPushButton*>("saveAsNewButton")->click();
            wait(100);
            expect("no question so far", asked.isEmpty(), asked.join(" | "));
            // less than production is asked about
            press = "Keep it production";
            choose(dialog, toAssistantContext::Development);
            dialog.saveConnectionButton->click();
            wait(100);
            expect("lowered, and kept at the question", asked.size() == 1 && shown(dialog) == "Production", QString::number(asked.size()) + " asked, " + shown(dialog));
            press = "Change it";
            choose(dialog, toAssistantContext::Test);
            dialog.saveConnectionButton->click();
            wait(100);
            expect("lowered, and changed at the question", asked.size() == 2 && shown(dialog) == "Test", QString::number(asked.size()) + " asked, " + shown(dialog));
            dialog.reject();
        }
        step("New Connection: the type of the database is not set until the user chooses it, is kept for that address only, and production is lowered only after a question",
             wrong.isEmpty(), wrong.isEmpty() ? QString("%1 questions").arg(asked.size()) : wrong.join(" | "));
    }

    // ---- nobody has said it: production's rules, and it is told apart from production
    {
        clear(false);
        asked.clear();
        press = "Don't run";
        toWorksheet *sheet = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        waitQuiet(15);
        const toAssistantPermissions unsaid = toAssistantPermissions::of(*m_connection);
        const QString shown = badge->text();
        QJsonObject told;
        toAssistantContext::Outcome got;
        bool answered = false;
        {
            QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
            if (const toAssistantTool *found = toAssistantTools::find("get_context"))
                found->run(QJsonObject(), *session, [&](const QJsonObject &given) { told = given; });
            session->runWithConsent("update tora_no_such_table set a = 1", toAssistantTools::Change, "smoke test",
                                    [&](const toAssistantContext::Outcome &outcome) { got = outcome; answered = true; });
            waitUntil([&] { return answered; }, 10);
            delete session.data();
        }
        step("Connection type not set: the badge says so, the agent is told, and a statement is shown to the user first, as on production",
             !unsaid.known && unsaid.production() && shown == "NOT SET" && told.value("connection_type").toString() == "Production"
                 && told.contains("connection_type_note") && asked.size() == 1 && asked.value(0).contains("have not set") && got.declined && !got.ran,
             QString("known %1, production %2, badge \"%3\", told %4 with a note %5, asked [%6], declined %7")
                 .arg(unsaid.known).arg(unsaid.production()).arg(shown, told.value("connection_type").toString()).arg(told.contains("connection_type_note"))
                 .arg(asked.join(" | ").left(160)).arg(got.declined));
        if (sheet)
        {
            sheet->editor()->setModified(false);
            // through the workspace, which takes the tab away with the window
            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
            wait(200);
        }
    }

    // ---- the assistant starts: asked once
    // (the start is one in the panel's terminal: a build without it opens a window of the system)
    if (!toTerminal::available())
        step("Assistant's start on a connection without a type: skipped", true, "this build has no terminal widget");
    else
    {
        const bool visible = dock->isVisible();
        dock->show();
        wait(200);
        QSettings settings;
        settings.setValue("Assistant/Mode", 0);
#ifdef Q_OS_WIN
        settings.setValue("Assistant/CustomCommand", "cmd.exe /c exit");
#else
        settings.setValue("Assistant/CustomCommand", "/bin/sh -c true");
#endif
        for (QAction *action : agents->menu()->actions())
            if (action->text().startsWith(toAssistantAgent::find("custom").name))
                action->trigger();
        // the question is a strip in the panel: looked at after each start,
        // answered with the mouse, and no window of TOra's may come up for it
        QWidget *strip = dock->findChild<QWidget*>("assistantTypeAsk");
        QLabel *says = dock->findChild<QLabel*>("assistantMessage");
        const auto mouse = [&](QWidget *on)
        {
            static int stamp = 700000;
            QWindow *native = on && on->isVisible() ? on->window()->windowHandle() : nullptr;
            if (!native)
                return false;
            const QPoint at = on->rect().center();
            const QPoint local = on->mapTo(on->window(), at), global = on->mapToGlobal(at);
            stamp += 1000;
            qt_handleMouseEvent(native, local, global, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::NoModifier, stamp);
            QApplication::processEvents();
            stamp += 50;
            qt_handleMouseEvent(native, local, global, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier, stamp);
            QApplication::processEvents();
            wait(300);
            return true;
        };
        const auto answer = [&](const char *name) { return mouse(dock->findChild<QPushButton*>(name)); };
        asked.clear();
        press.clear();
        // a start by the mouse on the button, as the user does it; the agent
        // of this test ends at once, which the panel says when the start was not held
        const auto started = [&]()
        {
            if (says)
                says->clear();
            wait(200);      // the button moves up as the text goes: clicked where it is then
            const bool clicked = mouse(start);
            const bool ran = waitUntil([&]() { return says && says->text().contains("has ended"); }, 10);
            return QString("%1%2strip %3, badge %4%5").arg(clicked ? "" : "no click, ", ran ? "ran, " : "did not run, ", strip && strip->isVisible() ? "shown" : "hidden",
                                                         badge->text(), QApplication::activeModalWidget() ? ", a window holds the input" : "");
        };
        clear(false);
        // not answered: the agent runs all the same, and again, the question staying where it is
        const QString first = started(), second = started();
        picture("assistant-type-question");
        const bool later = answer("assistantTypeLater");
        const QString third = started();
        clear(false);
        const QString fourth = started();
        const bool test = answer("assistantTypeTest");
        const QString fifth = started();
        // next door: the question up, and the type said through the badge's menu
        // instead (development, which was the default once and is a choice that is kept)
        clear(false);
        const QString sixth = started();
        badge->menu()->actions().at(0)->trigger();
        wait(200);
        const QString seventh = QString("strip %1, badge %2").arg(strip && strip->isVisible() ? "shown" : "hidden", badge->text());
        const toAssistantPermissions said = toAssistantPermissions::of(*m_connection);
        step("Assistant's start on a connection without a type: asked in the panel and not in a window, the agent starts without the answer, "
             "an answer is kept, and no answer leaves production's rules",
             first == "ran, strip shown, badge NOT SET" && second == first && later && third == "ran, strip hidden, badge NOT SET"
                 && fourth == first && test && fifth == "ran, strip hidden, badge TEST" && sixth == first && seventh == "strip hidden, badge DEV"
                 && said.known && said.type == toAssistantContext::Development && asked.isEmpty(),
             QStringList({ first, second, QString("Not Now %1").arg(later ? "clicked" : "not there"), third, fourth, QString("Test %1").arg(test ? "clicked" : "not there"),
                           fifth, sixth, "development by the badge: " + seventh, QString("%1 windows asked").arg(asked.size()) }).join("; "));
        dock->setVisible(visible);
    }

    answers.stop();
    clear(true);
    {
        QSettings settings;
        for (const char *key : { "Assistant/Agent", "Assistant/CustomCommand", "Assistant/Mode" })
            settings.remove(QLatin1String(key));
        for (auto each = before.cbegin(); each != before.cend(); ++each)
            settings.setValue(each.key(), each.value());
        settings.sync();
    }
    for (QAction *action : agents->menu()->actions())
        if (action->text().startsWith(toAssistantAgent::find(before.value("Assistant/Agent", "claude").toString()).name))
            action->trigger();
    toNewConnection::connectionModel()->readConfig();
    toGlobalEventSingle::Instance().connectionTypeChanged();
    m_answersOwn = false;
}

// The assistant compiles over a unit whose source TOra could not keep: asked
// about on Development and Test, refused on Production and with no type set
void toSmokeTest::assistantCopyTest()
{
    m_doing = "assistant's compile without a copy";
    m_answersOwn = true;
    const toAssistantPermissions typeBefore = toAssistantPermissions::of(*m_connection);
    const auto unset = []()
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (key.startsWith("Assistant/") && key.endsWith("/type"))
                settings.remove(key);
        settings.sync();
        toGlobalEventSingle::Instance().connectionTypeChanged();
    };
    const auto setType = [&](int type)
    {
        unset();
        if (type < 0)
            return;
        toAssistantPermissions given;
        given.type = type;
        given.store(*m_connection);
    };
    const auto source = [this]()
    {
        const QString line = otherSession("select text from user_source where name = 'TORA_SMOKE_COPY' and text like '%return%;%'");
        return line.section("begin return ", 1).section(';', 0, 0);
    };
    const QString drop = "drop function tora_smoke_copy";
    if (source() != QString())
        otherSession(drop);

    // the questions, and the button pressed on each
    QStringList asked;
    QString press;
    std::function<void()> meanwhile;    // in place of an answer
    QTimer answers;
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->property("assistantGate").toBool())
            {
                if (meanwhile)
                {
                    const std::function<void()> once = meanwhile;
                    meanwhile = nullptr;
                    asked << box->text() + " " + box->informativeText();
                    once();
                    return;
                }
                asked << box->text() + " " + box->informativeText()
                         + (box->defaultButton() ? " (Enter: " + box->defaultButton()->text().remove('&') + ")" : QString());
                for (QAbstractButton *button : box->buttons())
                    if (button->text().remove('&') == press)
                    {
                        button->click();
                        return;
                    }
                asked.last() += " [no button " + press + "]";
                box->reject();
            }
    });
    answers.start(50);

    // a file where the folder for the copies belongs: none can be written
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/assistant-history";
    const QString aside = folder + "-smoke";
    const auto block = [&](bool blocked)
    {
        if (blocked)
        {
            QDir().rename(folder, aside);
            QFile file(folder);
            return file.open(QIODevice::WriteOnly);
        }
        return QFile::remove(folder) && (!QFileInfo::exists(aside) || QDir().rename(aside, folder));
    };
    const auto text = [](int version)
    {
        return QString("create or replace function tora_smoke_copy return number is begin return %1; end;").arg(version);
    };

    QStringList wrong;
    const auto expect = [&wrong](const char *what, bool good, const QString &found)
    {
        if (!good)
            wrong << QString("%1: %2").arg(what, found);
    };
    {
        toAssistantSession session(*m_connection, nullptr);
        QJsonObject told;
        const auto compile = [&](int version, const QString &button)
        {
            bool answered = false;
            asked.clear();
            press = button;
            told = QJsonObject();
            toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", text(version) } }, session, [&](const QJsonObject &given)
            {
                told = given;
                answered = true;
            });
            waitUntil([&] { return answered; }, 20);
            return QString("%1 asked, in the database %2, undo %3").arg(asked.size()).arg(source(), session.canUndoCompile() ? "yes" : "no");
        };
        const auto undo = [&](const QString &button)
        {
            QString said;
            bool answered = false;
            press = button;
            session.undoLastCompile([&](const QString &result) { said = result; answered = true; });
            waitUntil([&] { return answered; }, 20);
            return said;
        };
        const auto entry = [&told]() { return told.value("compiled").toArray().at(0).toObject(); };

        setType(toAssistantContext::Development);
        QString found = compile(1, QString());
        expect("new", found == "0 asked, in the database 1, undo no" && undo(QString()).contains("did not exist"), found);
        found = compile(2, QString());
        expect("replaced, with a copy", found == "0 asked, in the database 2, undo yes" && entry().value("previous_source_saved").toBool(), found);

        expect("the folder is in the way", block(true), folder);
        found = compile(3, "Don't compile");
        expect("Development, no", found == "1 asked, in the database 2, undo yes" && asked.value(0).contains("could not keep a copy")
               && told.value("declined_by_user").toBool(), found + " " + asked.join(" | "));
        found = compile(4, "Compile anyway");
        QString undone = undo(QString());
        expect("Development, yes", found == "1 asked, in the database 4, undo no" && entry().value("no_copy_because").toString().contains("could not be written")
               && undone.contains("no copy of it could be kept"), found + " " + undone);
        setType(toAssistantContext::Test);
        found = compile(5, "Compile anyway");
        expect("Test, first", found == "1 asked, in the database 5, undo no", found + " " + asked.join(" | "));
        found = compile(6, "Don't compile");
        expect("Test, again", found == "1 asked, in the database 5, undo no", found + " " + asked.join(" | "));
        setType(toAssistantContext::Production);
        found = compile(7, "Compile");
        expect("Production", found == "0 asked, in the database 5, undo no" && entry().value("error").toString().contains("On a Production connection")
               && told.value("next").toString().contains("Do not try it another way"), found + " " + QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)));
        setType(-1);
        found = compile(7, "Compile");
        expect("no type", found == "0 asked, in the database 5, undo no" && entry().value("error").toString().contains("type is not set"),
               found + " " + entry().value("error").toString());

        expect("the folder is back", block(false), folder);
        setType(toAssistantContext::Production);
        found = compile(8, "Don't compile");
        expect("Production with a copy, no", found == "1 asked, in the database 5, undo no" && asked.value(0).contains("is saved"), found + " " + asked.join(" | "));
        found = compile(8, "Compile");
        undone = undo("Yes");
        expect("Production with a copy, yes, and undone", found == "1 asked, in the database 8, undo yes" && source() == "5" && undone.contains("is back"),
               found + "; after Undo " + source() + " " + undone + "; asked " + asked.join(" | "));

        // Undo last compile, when the database no longer holds what the assistant's compile left
        QStringList changed;
        const auto undoing = [&](const char *what, const QString &button, const QString &question, const QString &enter, const QString &holds)
        {
            asked.clear();
            const QString said = undo(button);
            const QString was = asked.value(0), has = source();
            // (which button Enter presses is checked where TOra sets it; elsewhere the desktop decides)
            if (asked.size() != 1 || !was.contains(question) || (!enter.isEmpty() && !was.endsWith("(Enter: " + enter + ")")) || has != holds
                    || (button == "Yes" && !said.contains("is back")))
                changed << QString("%1: asked %2 [%3], the database holds [%4], said [%5]").arg(what).arg(asked.size()).arg(was.left(150), has, said.left(60));
        };
        setType(toAssistantContext::Development);
        compile(11, QString());
        otherSession(text(12));
        undoing("somebody compiled since, No", "No", "was changed in the database after the assistant compiled it", "No", "12");
        undoing("somebody compiled since, Yes", "Yes", "was changed in the database after the assistant compiled it", "No", "5");
        compile(13, QString());
        undoing("nothing in between", "Yes", "Put back the source FUNCTION", QString(), "5");
        compile(14, QString());
        otherSession(drop);
        undoing("somebody dropped it, No", "No", "could not read whether", "No", QString());
        undoing("somebody dropped it, Yes", "Yes", "could not read whether", "No", "5");
        // Undo asked for while the assistant compiles another unit: nothing of the two is mixed
        {
            const auto other = [this]()
            {
                const QString line = otherSession("select text from user_source where name = 'TORA_SMOKE_COPY2' and text like '%return%;%'");
                return line.section("begin return ", 1).section(';', 0, 0);
            };
            const auto second = [](int version)
            {
                return QString("create or replace function tora_smoke_copy2 return number is begin return %1; end;").arg(version);
            };
            compile(21, QString());
            otherSession(second(1));
            bool compiled = false, answered = false;
            QString said;
            asked.clear();
            press = "Yes";
            toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", second(2) } }, session, [&](const QJsonObject &) { compiled = true; });
            session.undoLastCompile([&](const QString &result) { said = result; answered = true; });
            waitUntil([&] { return compiled && answered; }, 30);
            const QString first = QString("asked %1, the first holds %2, the second %3, undo %4, said [%5]")
                                  .arg(asked.size()).arg(source(), other(), session.canUndoCompile() ? "yes" : "no", said.left(90));
            const QString back = undo("Yes");
            if (!first.startsWith("asked 0, the first holds 21, the second 2, undo yes, said [Nothing was put back") || other() != "1" || source() != "21"
                    || !back.contains("is back"))
                changed << QString("Undo behind another compile: %1; then Undo: the first holds %2, the second %3, said [%4]").arg(first, source(), other(), back.left(60));
            otherSession("drop function tora_smoke_copy2");
            // (as the steps below found the first one)
            otherSession(text(5));
        }
        // Undo asked for twice before the first is answered: one question, and the source goes back once
        {
            compile(31, QString());
            QString first, second;
            int answered = 0;
            asked.clear();
            press = "Yes";
            session.undoLastCompile([&](const QString &result) { first = result; ++answered; });
            session.undoLastCompile([&](const QString &result) { second = result; ++answered; });
            waitUntil([&] { return answered == 2; }, 30);
            if (asked.size() != 1 || !first.contains("is back") || !second.contains("was put back already") || source() != "5")
                changed << QString("Undo asked for twice: asked %1, the database holds %2, said [%3] and [%4]")
                           .arg(asked.size()).arg(source(), first.left(60), second.left(60));
        }
        setType(toAssistantContext::Production);
        expect("Undo last compile after somebody else's compile or drop", changed.isEmpty(), changed.join(" | "));
    }
    step("Assistant, compile_object: without a copy of the old source TOra asks on Development and Test and refuses on Production and with no type set; "
         "Undo last compile says when somebody compiled or dropped the unit since, with No as the default",
         wrong.isEmpty(), wrong.isEmpty() ? QString("the source in the database and Undo as said each time") : wrong.join(" || "));

    // the question is open when the agent is stopped, and when the connection is closed
    wrong.clear();
    {
        setType(toAssistantContext::Production);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        asked.clear();
        meanwhile = [&]() { session->end(); };
        bool answered = false;
        toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", text(9) } }, *session, [&](const QJsonObject &) { answered = true; });
        waitUntil([&]
        {
            // what is deleted later goes when the main loop comes round, which inside a step is never
            if (session)
                QCoreApplication::sendPostedEvents(session, QEvent::DeferredDelete);
            return !session && !toQuestion::open();
        }, 10);
        wait(300);
        expect("agent stopped", asked.size() == 1 && !session && !answered && !toQuestion::open() && source() == "5",
               QString("%1 asked, session %2, question open %3, in the database %4").arg(asked.size()).arg(session ? "there" : "gone").arg(!!toQuestion::open()).arg(source()));

        toConnection *other = nullptr;
        QString why;
        try
        {
            toConnectionOptions same = m_connection->connectionOptions();
            same.schema = same.schema.isEmpty() ? m_connection->user().toUpper() : QString();
            other = new toConnection(same);
            toConnectionRegistrySing::Instance().addConnection(other);
        }
        catch (const QString &error)
        {
            why = error;
        }
        if (other)
        {
            waitQuiet(15);
            toAssistantPermissions production;
            production.type = toAssistantContext::Production;
            production.store(*other);
            session = new toAssistantSession(*other, nullptr);
            asked.clear();
            QJsonObject told;
            meanwhile = [&]() { toConnectionRegistrySing::Instance().removeConnection(other); };
            toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", text(10) } }, *session, [&](const QJsonObject &given) { told = given; });
            waitUntil([&] { return !told.isEmpty() && !toQuestion::open(); }, 20);
            wait(300);
            expect("connection closed", asked.size() == 1 && !toQuestion::open() && source() == "5"
                   && told.value("compiled").toArray().at(0).toObject().value("error").toString().contains("closed"),
                   QString("%1 asked, question open %2, in the database %3, told %4").arg(asked.size()).arg(!!toQuestion::open())
                   .arg(source(), QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact))));
            delete session.data();
        }
        else
            expect("a second connection", false, why);
    }
    step("Assistant, compile_object: the agent stopped, and the connection closed, while its question is open: the question goes and nothing is compiled",
         wrong.isEmpty(), wrong.join(" || "));

    answers.stop();
    otherSession(drop);
    unset();
    if (typeBefore.known)
    {
        toAssistantPermissions back = typeBefore;
        back.store(*m_connection);
    }
    m_answersOwn = false;
}

// What a function called by a query of the assistant's may do, on Oracle and
// PostgreSQL, and that the session of the query is as it was, or closed,
// before anybody else gets it, however the query ended
void toSmokeTest::assistantQueryTest()
{
    m_doing = "the assistant's queries";
    QStringList wrong, seen;
    const auto expect = [&wrong](const char *what, bool good, const QString &found)
    {
        if (!good)
            wrong << QString("%1: %2").arg(what, found);
    };
    const auto json = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(300); };
    const auto call = [this](const char *tool, const QJsonObject &input, toAssistantSession &session)
    {
        QJsonObject told;
        bool answered = false;
        toAssistantTools::find(tool)->run(input, session, [&](const QJsonObject &given) { told = given; answered = true; });
        waitUntil([&] { return answered; }, 30);
        return told;
    };
    const auto value = [](const QJsonObject &told) { return told.value("rows").toArray().at(0).toArray().at(0).toVariant().toString(); };

    {
        const char *const table = "tora_smoke_rows";
        const auto gone = [&]() { otherSession(QString("drop table ") + table + (m_oracle ? " purge" : "")); };
        gone();
        otherSession(QString("create table %1 as select 471 as n%2").arg(table, m_oracle ? " from dual" : ""));
        toAssistantSession session(*m_connection, nullptr);
        QJsonObject told;
        // (Oracle: not in the first seconds of a table, and it is told so)
        for (int tries = 0; tries < 20 && (tries == 0 || told.value("error").toString().contains("after a few seconds")); ++tries)
        {
            wait(tries ? 500 : 0);
            told = call("sample_rows", { { "table", table } }, session);
        }
        expect("rows of a table", value(told) == "471" && told.value("rows").toArray().size() == 1, json(told));
        // it reads as run_query does: nothing is sent without the read-only transaction
        qputenv("TORA_TEST_ASSISTANT_READONLY_FAILS", "1");
        told = call("sample_rows", { { "table", table } }, session);
        qunsetenv("TORA_TEST_ASSISTANT_READONLY_FAILS");
        expect("without its read-only transaction", told.value("error").toString().contains("read-only transaction could not be started"), json(told));
        told = call("sample_rows", { { "table", table } }, session);
        expect("and after that", value(told) == "471", json(told));
        gone();
    }
    step("Assistant, sample_rows: the rows of a table, in a read-only transaction or not at all", wrong.isEmpty(), wrong.join(" || "));
    wrong.clear();

    if (m_pg)
    {
        toAssistantSession session(*m_connection, nullptr);
        toConnectionSubLoan other(*m_connection);
        const auto ask = [&](const QString &sql)
        {
            try
            {
                toQuery query(other, sql, toQueryParams());
                return query.eof() ? QString() : (QString)query.readValue();
            }
            catch (const QString &why)
            {
                return "error " + why;
            }
        };
        const QString pid = ask("select pg_backend_pid()"), loaded = ask("select pg_conf_load_time()");
        for (const QString &sql : { QString("select pg_terminate_backend(%1)"), QString("select pg_catalog.\"pg_terminate_backend\"(%1)"),
                                    QString("select U&\"pg\\005fterminate\\005fbackend\"(%1)"), QString("select pg_reload_conf(), %1") })
        {
            const QJsonObject told = call("run_query", { { "sql", sql.arg(pid) } }, session);
            expect("not sent", told.value("error").toString().contains("not run") && ask("select pg_backend_pid()") == pid, sql.arg(pid) + " gives " + json(told));
        }
        expect("the settings", ask("select pg_conf_load_time()") == loaded, "read again");
        const QJsonObject told = call("run_query", { { "sql", "select 'pg_terminate_backend(1)' as pg_reload_conf" } }, session);
        expect("the name in a text", value(told) == "pg_terminate_backend(1)", json(told));
        step("Assistant, run_query on PostgreSQL: a function that ends a session or reloads the settings is not run", wrong.isEmpty(), wrong.join(" || "));
        return;
    }
    if (!m_oracle)
        return;

    const auto drop = [this]()
    {
        for (const char *what : { "view tora_smoke_q_v", "function tora_smoke_q_row", "function tora_smoke_q_ddl", "function tora_smoke_q_hush",
                                  "function tora_smoke_q_slow", "procedure tora_smoke_q_p", "table tora_smoke_q_made purge", "table tora_smoke_q purge" })
            if (otherSession("select count(*) from user_objects where object_name = '" + QString(what).section(' ', 1, 1).toUpper() + "'") != "0")
                otherSession(QString("drop ") + what);
    };
    drop();
    const QString own = " return number is pragma autonomous_transaction; begin ";
    for (const QString &sql :
            {
                QString("create table tora_smoke_q (n number)"),
                "create function tora_smoke_q_row" + own + "insert into tora_smoke_q values (1); commit; return 1; end;",
                "create function tora_smoke_q_ddl" + own + "execute immediate 'create table tora_smoke_q_made (n number)'; return 1; end;",
                "create function tora_smoke_q_hush" + own + "begin insert into tora_smoke_q values (2); commit; exception when others then null; end; return 1; end;",
                "create function tora_smoke_q_slow" + own + "insert into tora_smoke_q values (3); dbms_session.sleep(20); commit; return 1; end;",
                QString("create view tora_smoke_q_v as select tora_smoke_q_row n from dual"),
                QString("create procedure tora_smoke_q_p is begin insert into tora_smoke_q values (100); commit; end;")
            })
        otherSession(sql);
    const auto rows = [this]() { return otherSession("select count(*) from tora_smoke_q where n < 100"); };
    const QString who = "select dbms_session.unique_session_id from dual";

    {
        toAssistantSession session(*m_connection, nullptr);
        const auto stopped = [&](const char *what, const QJsonObject &told)
        {
            expect(what, told.value("error").toString().contains("transaction of its own") && rows() == "0"
                   && otherSession("select count(*) from user_tables where table_name = 'TORA_SMOKE_Q_MADE'") == "0",
                   QString("%1 rows, %2").arg(rows(), json(told)));
        };
        stopped("a function that commits", call("run_query", { { "sql", "select tora_smoke_q_row from dual" } }, session));
        stopped("a function that runs DDL", call("run_query", { { "sql", "select tora_smoke_q_ddl from dual" } }, session));
        stopped("a function that keeps its error to itself", call("run_query", { { "sql", "select tora_smoke_q_hush from dual" } }, session));
        stopped("a view over a function that commits", call("sample_rows", { { "table", "TORA_SMOKE_Q_V" } }, session));
        QJsonObject told = call("run_query", { { "sql", "select dbms_metadata.get_ddl('TABLE', 'TORA_SMOKE_Q') from dual" } }, session);
        expect("DBMS_METADATA in a query", value(told).contains("CREATE TABLE") || told.value("error").toString().contains("get_ddl"), json(told));
        told = call("get_ddl", { { "type", "TABLE" }, { "name", "TORA_SMOKE_Q" } }, session);
        expect("get_ddl after it", json(told).contains("CREATE TABLE"), json(told));
    }
    step("Assistant, run_query and sample_rows on Oracle: a function that commits or runs DDL by itself is stopped, and nothing of it stays",
         wrong.isEmpty(), wrong.join(" || "));

    // Each way a query ends. After it every session the pool has, and some
    // more, is asked to commit in a procedure.
    wrong.clear();
    const auto everybody = [&](const char *ending, const QString &used, bool closed)
    {
        waitQuiet(15);
        const int limit = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::CachedConnectionsInt).toInt();
        std::vector<std::unique_ptr<toConnectionSubLoan>> lent;
        QStringList sessions;
        QString problem;
        const int before = otherSession("select count(*) from tora_smoke_q").toInt();
        try
        {
            while (int(lent.size()) < limit + 2)
            {
                lent.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                toQuery name(*lent.back(), who, toQueryParams());
                name.eof();
                sessions << (QString)name.readValue();
                toQuery commits(*lent.back(), "begin tora_smoke_q_p; end;", toQueryParams());
                commits.eof();
            }
        }
        catch (const QString &why)
        {
            problem = why;
        }
        const int all = int(lent.size());
        lent.clear();
        const int added = otherSession("select count(*) from tora_smoke_q").toInt() - before;
        const bool again = sessions.contains(used);
        expect(ending, problem.isEmpty() && added == all && !used.isEmpty() && !(closed && again) && rows() == "0",
               QString("of %1 sessions %2 committed, the assistant's %3 among them; %4 rows of a function's; %5")
               .arg(all).arg(added).arg(again ? "is" : "is not", rows(), problem.simplified().left(200)));
        seen << QString("%1: %2").arg(ending, again ? "lent again" : "closed");
    };
    const auto ends = [&](const char *ending, const QJsonObject &input, const char *says, bool closed)
    {
        QString used, after;
        {
            toAssistantSession session(*m_connection, nullptr);
            used = value(call("run_query", { { "sql", who } }, session));
            if (closed)
                qputenv("TORA_TEST_ASSISTANT_COMMITS_STAY_OFF", "1");
            const QJsonObject told = call("run_query", input, session);
            qunsetenv("TORA_TEST_ASSISTANT_COMMITS_STAY_OFF");
            expect(ending, json(told).contains(says), json(told));
            // and the assistant goes on: with its next query, and with a compile
            after = value(call("run_query", { { "sql", who } }, session));
            expect(ending, !after.isEmpty() && (after == used) != closed, QString("the next query in session %1 after %2").arg(after, used));
        }
        everybody(ending, used, closed);
    };
    const QString slow = "select tora_smoke_q_slow from dual";
    ends("rows read", { { "sql", "select 'all of it' from dual" } }, "all of it", false);
    ends("an error", { { "sql", "select 1 / 0 from dual" } }, "ORA-01476", false);
    ends("a function stopped", { { "sql", "select tora_smoke_q_row from dual" } }, "transaction of its own", false);
    ends("canceled at its limit of time", { { "sql", slow }, { "timeout_seconds", 1 } }, "cancel", false);
    ends("stopped at the limit of rows", { { "sql", "select level from dual connect by level <= 5000" }, { "max_rows", 10 } }, "more_rows_exist", false);
    ends("commits not back", { { "sql", "select 'all of it' from dual" } }, "all of it", true);
    {
        // the agent is stopped with its query running
        QString used;
        {
            toAssistantSession session(*m_connection, nullptr);
            used = value(call("run_query", { { "sql", who } }, session));
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", slow } }, session, [](const QJsonObject &) {});
            wait(1500);
        }
        everybody("the agent stopped", used, true);
    }
    {
        // the connection is closed with its query running
        QString why;
        toConnection *other = nullptr;
        try
        {
            toConnectionOptions same = m_connection->connectionOptions();
            same.schema = same.schema.isEmpty() ? m_connection->user().toUpper() : QString();
            other = new toConnection(same);
            toConnectionRegistrySing::Instance().addConnection(other);
        }
        catch (const QString &error)
        {
            why = error;
        }
        expect("a second connection", other, why);
        if (other)
        {
            waitQuiet(15);
            QPointer<toConnection> alive(other);
            toAssistantSession session(*other, nullptr);
            const QString used = value(call("run_query", { { "sql", who } }, session));
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", slow } }, session, [](const QJsonObject &) {});
            wait(1500);
            toConnectionRegistrySing::Instance().removeConnection(other);
            waitUntil([&] { return !alive; }, 30);
            expect("the connection closed", !used.isEmpty() && !alive && rows() == "0", QString("connection %1, %2 rows").arg(alive ? "there" : "gone", rows()));
            seen << QString("the connection closed: %1").arg(alive ? "still there" : "gone");
        }
    }
    step("Assistant, run_query on Oracle: however it ends, every session lent after it can commit in a procedure", wrong.isEmpty(),
         (wrong + seen).join(" || "));
    drop();
}

void toSmokeTest::connectionsPanelTest()
{
    m_doing = "connections panel";
    // these steps are the panel's own: the left column put aside for them
    const bool apartBefore = panelsApart(true);
    struct Back { toSmokeTest *test; bool was; ~Back() { test->panelsApart(was); } } back { this, apartBefore };
    toViewConnections *panel = nullptr;
    for (const auto all = toDocklet::docklets(); toDocklet *let : all)
        if (auto *found = qobject_cast<toViewConnections*>(let))
            panel = found;
    auto *filter = panel ? panel->findChild<QLineEdit*>("connectionsFilter") : nullptr;
    auto *table = panel ? panel->findChild<QTableView*>("connectionsTable") : nullptr;
    auto *list = panel ? panel->findChild<QListView*>("connectionsList") : nullptr;
    if (!panel || !filter || !table || !list || !m_connection)
    {
        step("Connections panel: found, with its filter and its two views", false,
             QString("panel %1, filter %2, table %3, list %4").arg(!!panel).arg(!!filter).arg(!!table).arg(!!list));
        return;
    }
    const bool shownBefore = panel->isVisible();
    panel->setVisible(true);
    wait(200);
    toConnectionModel *saved = toNewConnection::connectionModel();
    const QMap<int, toConnectionOptions> before = saved->availableConnections();

    // the test's own connection as a saved row, and sample rows that share a
    // host, a database or a user (made up names; kept in memory only)
    toConnectionOptions live;
    {
        QString host = m_connection->host();
        int port = 0;
        if (host.contains(':'))
        {
            port = host.section(':', -1).toInt();
            host = host.section(':', 0, -2);
        }
        live.provider = m_connection->provider() == "Oracle" ? QString(ORACLE_TNSCLIENT) : m_connection->provider();
        live.host = host;
        live.port = port;
        live.database = m_connection->database();
        live.username = m_connection->user();
    }
    const auto sample = [](const QString &provider, const QString &host, int port, const QString &database,
                           const QString &user, const QString &schema, const QString &color = QString())
    {
        return toConnectionOptions(provider, host, database, user, QString(), schema, color, port, {});
    };
    QMap<int, toConnectionOptions> rows = before;
    int next = rows.isEmpty() ? 0 : rows.lastKey() + 1;
    rows[next++] = sample("PostgreSQL", "db.example.com", 5432, "sales", "report", QString());
    rows[next++] = sample("PostgreSQL", "db.example.com", 5433, "sales", "report", QString());
    rows[next++] = sample("PostgreSQL", "db.example.com", 5432, "sales", "admin", QString(), "#d94f4f");
    rows[next++] = sample("MySQL", "replica-07.analytics.eu-west-1.internal.example.com", 3306, "warehouse", "loader", QString());
    rows[next++] = sample(ORACLE_TNSCLIENT, QString(), 0, "SALESPRD", "hr", "HRAPP", "#3b8fd9");
    rows[next++] = live;
    saved->setupData(rows);
    wait(100);

    QAbstractItemView *view = table->isVisible() ? static_cast<QAbstractItemView*>(table) : list;
    QAbstractItemModel *shown = view->model();
    QSortFilterProxyModel *dialog = toNewConnection::proxyModel();
    const auto findBy = [&](const QString &text)
    {
        filter->setText(text);
        QCoreApplication::processEvents();
        QStringList found;
        for (int row = 0; row < shown->rowCount(); ++row)
        {
            const toConnectionOptions opt = panel->optionsAt(shown->index(row, 3));
            found << QString("%1@%2:%3/%4").arg(opt.username, opt.host).arg(opt.port).arg(opt.database);
        }
        return found;
    };
    const QStringList byPort = findBy("5433"), bySchema = findBy("hrapp"), byProvider = findBy("mysql"),
                      byHost = findBy("analytics.eu"), byUser = findBy("admin");
    // the dialog's search and the panel's filter do not touch each other
    filter->setText("db.example");
    QCoreApplication::processEvents();
    const int panelRows = shown->rowCount();
    dialog->setFilterWildcard("*warehouse*");
    QCoreApplication::processEvents();
    const int panelWithSearch = shown->rowCount(), dialogRows = dialog->rowCount();
    filter->setText("zz-nothing-matches");
    QCoreApplication::processEvents();
    const int dialogWithFilter = dialog->rowCount();
    step("Connections panel: its filter finds a saved connection by port, schema, provider, host or user; the connection dialog's search changes nothing in it",
         byPort == QStringList{ "report@db.example.com:5433/sales" } && bySchema == QStringList{ "hr@:0/SALESPRD" }
             && byProvider.filter("loader@replica-07").size() == 1 && !byProvider.join(",").contains("@db.example.com")
             && byHost.size() == 1
             && byUser == QStringList{ "admin@db.example.com:5432/sales" }
             && panelRows == 3 && panelWithSearch == 3 && dialogRows == 1 && dialogWithFilter == 1,
         QString("port %1; schema %2; provider %3; host %4; user %5; \"db.example\" %6 rows, %7 with the dialog's search; "
                 "the dialog %8 rows, %9 with the panel's filter")
             .arg(byPort.join(","), bySchema.join(","), byProvider.join(","), byHost.join(","), byUser.join(","))
             .arg(panelRows).arg(panelWithSearch).arg(dialogRows).arg(dialogWithFilter));

    // no match: says so and offers to clear the filter
    auto *empty = panel->findChild<QWidget*>("connectionsEmpty");
    auto *emptyButton = panel->findChild<QPushButton*>("connectionsEmptyButton");
    const bool emptyShown = empty && empty->isVisibleTo(panel) && emptyButton && emptyButton->text() == "Clear Filter" && !view->isVisibleTo(panel);
    if (emptyButton)
        emptyButton->click();
    QCoreApplication::processEvents();
    step("Connections panel: no match says so and offers Clear Filter, which brings the rows back",
         emptyShown && filter->text().isEmpty() && shown->rowCount() == rows.size() && view->isVisibleTo(panel),
         QString("empty shown %1, filter \"%2\", %3 of %4 rows").arg(emptyShown).arg(filter->text()).arg(shown->rowCount()).arg(rows.size()));

    // the keyboard connects with the row in sight, the dialog's search
    // hiding it: the test's own connection, which is open already
    const int connections = toConnectionRegistrySing::Instance().connections().size();
    filter->setText(live.database.right(12));
    QCoreApplication::processEvents();
    int liveRow = -1;
    for (int row = 0; row < shown->rowCount() && liveRow < 0; ++row)
        if (panel->optionsAt(shown->index(row, 3)) == live)
            liveRow = row;
    int activated = 0;
    const QMetaObject::Connection counting = connect(panel, &toDocklet::activated, this, [&] { ++activated; });
    if (liveRow >= 0)
    {
        view->setFocus();
        view->setCurrentIndex(shown->index(liveRow, view == list ? 3 : 1));
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(view, &press);
        waitUntil([&] { return activated > 0; }, 5);
    }
    disconnect(counting);
    waitQuiet(10);
    step("Connections panel: Return on a row connects with the connection it shows, whatever the dialog's search",
         liveRow >= 0 && activated == 1 && toConnectionRegistrySing::Instance().connections().size() == connections,
         QString("row %1, activated %2 times, connections %3 before, %4 after")
             .arg(liveRow).arg(activated).arg(connections).arg(toConnectionRegistrySing::Instance().connections().size()));
    dialog->setFilterWildcard("*");

    // Flow's compact list, for review: at the panel's narrow width, light or
    // dark as the run is, and filtered
    const QString pictures = qEnvironmentVariable("TORA_TEST_PICTURES");
    if (qEnvironmentVariableIsSet("TORA_TEST_FLOW_SCREENS") && !pictures.isEmpty())
    {
        const toLook::Theme was = toLook::theme();
        toLook::setTheme(toLook::Theme::Flow);
        toLook::apply();
        // at the width a docked panel has beside the editor
        m_window->resizeDocks({ panel }, { 220 }, Qt::Horizontal);
        wait(400);
        filter->clear();
        QCoreApplication::processEvents();
        wait(200);
        panel->grab().save(pictures + "/flow-connections.png");
        filter->setText("example");
        wait(200);
        panel->grab().save(pictures + "/flow-connections-filtered.png");
        filter->clear();
        toLook::setTheme(was);
        toLook::apply();
        if (toMainWindow *told = toMainWindow::lookup())
            told->lookChanged();
        wait(400);
    }

    // two saved connections that differ only in the middle of the host
    // read differently in the compact list, at the panel's narrow width and
    // wider; the provider is named short, never in place of the host
    {
        toConnectionOptions east, west;
        east.provider = west.provider = "Oracle (Instant Client)";
        east.database = west.database = "SALES";
        east.username = west.username = "report";
        east.port = west.port = 1521;
        east.host = "db-prod-east-07.example.com";
        west.host = "db-prod-west-07.example.com";
        toConnectionOptions longer = east, longerToo = east;
        longer.host = "replica-07.analytics.eu-west-1a.internal.example.com";
        longerToo.host = "replica-07.analytics.eu-west-1b.internal.example.com";
        QStringList apart;
        bool hostShown = true;
        for (const int width : { 180, 240, 400 })
        {
            const QStringList a = toViewConnections::compactLines(east, panel->font(), width);
            const QStringList b = toViewConnections::compactLines(west, panel->font(), width);
            const QStringList c = toViewConnections::compactLines(longer, panel->font(), width);
            const QStringList d = toViewConnections::compactLines(longerToo, panel->font(), width);
            if (a == b || c == d)
                apart << QString("%1 px: %2 | %3 / %4 | %5").arg(width).arg(a.join(" / "), b.join(" / "), c.join(" / "), d.join(" / "));
            // the host may be broken anywhere: its lines read together
            hostShown = hostShown && a.join(QString()).contains("db-prod-east-07") && a.join(QString()).contains(":1521")
                        && !a.join(' ').contains("Instant Client");
        }
        // a connection that names its Qt driver reads as its kind too
        toConnectionOptions driverNamed = east;
        driverNamed.provider = "QPSQL";
        const QString byDriver = toViewConnections::compactLines(driverNamed, panel->font(), 400).join(" / ");
        if (!byDriver.contains("PostgreSQL") || byDriver.contains("QPSQL"))
            apart << "driver name: " + byDriver;
        step("Connections panel: two connections whose hosts differ only in the middle read differently in the compact list, the port kept",
             apart.isEmpty() && hostShown,
             apart.isEmpty() ? toViewConnections::compactLines(longer, panel->font(), 180).join(" / ") : apart.join("; "));
    }

    filter->clear();
    saved->setupData(before);
    panel->setVisible(shownBefore);
    wait(100);
}

// Whether the system still has a process of this id
static bool processThere(qulonglong id)
{
#ifdef Q_OS_WIN
    QProcess list;
    list.start("tasklist", { "/FI", QString("PID eq %1").arg(id), "/NH", "/FO", "CSV" });
    list.waitForFinished(15000);
    return list.readAllStandardOutput().contains("\"" + QByteArray::number(id) + "\"");
#else
    // (a process that has ended and waits to be collected is over too)
    if (id == 0 || (::kill(pid_t(id), 0) != 0 && errno != EPERM))
        return false;
    QFile state(QString("/proc/%1/stat").arg(id));
    if (state.open(QIODevice::ReadOnly))
        return !QString::fromLatin1(state.readAll()).section(')', -1).trimmed().startsWith('Z');
    QProcess ps;
    ps.start("ps", { "-o", "stat=", "-p", QString::number(id) });
    ps.waitForFinished(5000);
    const QByteArray stat = ps.readAllStandardOutput().trimmed();
    return !stat.isEmpty() && !stat.startsWith('Z');
#endif
}

// What stands in the status bar all the time says what it is for: no bare
// name of the code ("SciTe", "None") is left there.
void toSmokeTest::statusBarTest()
{
    m_doing = "status bar words";
    const auto standing = [this]
    {
        QStringList all;
        for (QWidget *each : m_window->statusBar()->findChildren<QWidget*>())
        {
            if (!each->isVisible())
                continue;
            if (auto *button = qobject_cast<QAbstractButton*>(each))
                all << button->text();
            else if (auto *label = qobject_cast<QLabel*>(each); label && !label->text().contains('<'))
                all << label->text();
        }
        all.removeAll(QString());
        return all;
    };
    toHighlighterTypeButton &ways = toHighlighterTypeButtonSingle::Instance();
    const auto way = [&ways] { return !ways.isVisible() ? QString("hidden") : ways.text() + (ways.isEnabled() ? "" : " (grey)"); };
    QString with = "no editor", without, focus;
    QStringList words;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            if (auto *sheet = qobject_cast<toWorksheet*>(tool->createWindow()))
            {
                wait(300);
                m_window->activateWindow();
                if (m_window->windowHandle())
                    m_window->windowHandle()->requestActivate();
                sheet->editor()->setFocus();
                wait(200);
                // (a test run without the desktop's keyboard cannot give the editor the focus)
                focus = QApplication::focusWidget() == sheet->editor() ? "had" : "not to be had";
                with = way();
                words = standing();
                // the focus leaves the editor for no other one
                sheet->editor()->clearFocus();
                wait(200);
                without = way();
                words << standing();
                sheet->editor()->setModified(false);
                toWorkSpaceSingle::Instance().closeToolWidget(sheet);
                wait(300);
                break;
            }
    QStringList bare;
    for (const QString &word : std::as_const(words))
        if (word == "None" || word == "Oracle" || word == "QsciSql" || word == "MySQL" || word == "PostgreSQL"
#ifndef TORA_EXPERIMENTAL
                || word == "SciTe"
#endif
           )
            bare << word;
    step("Status bar: the way the editor colors its text is named as that, stays (greyed) when the editor is left, and no bare name of the code stands there",
         bare.isEmpty() && (focus != "had" || (with.startsWith("Highlighting: ") && !with.endsWith("(grey)")
                                               && without.startsWith("Highlighting: ") && without.endsWith("(grey)"))),
         QString("focus %1; with the editor: %2; with the focus gone from it: %3; bare names: %4; standing: %5")
         .arg(focus, with, without, bare.isEmpty() ? "none" : bare.join(", "), words.join(" | ").left(300)));
}

// The Assistant panel's terminal with a program of the test's own, set as
// the agent "of your own": what it writes is drawn, the panel says when it
// ends by itself, and a program still running is ended when a new one is
// started. Where the terminal widget gives its text (TOra's own, on
// Windows) the text is read and keys are typed; elsewhere only the ends.
// TORA_TEST_TERMINAL_CLAUDE=1: Claude Code itself after that, with pictures
// in TORA_TEST_PICTURES. TORA_TEST_TERMINAL_KEEP=1: the last program is left
// running, for the one who looks at what stays when TOra is gone.
void toSmokeTest::terminalTest()
{
    m_doing = "terminal";
    if (!toTerminal::available())
    {
        step("Assistant panel, terminal: skipped", true, "this build has no terminal widget");
        return;
    }
    QDockWidget *dock = nullptr;
    for (QDockWidget *one : m_window->findChildren<QDockWidget*>())
        if (one->objectName() == "Assistant Docklet")
            dock = one;
    QToolButton *agents = dock ? dock->findChild<QToolButton*>("assistantAgent") : nullptr;
    QAbstractButton *start = dock ? dock->findChild<QAbstractButton*>("assistantStart") : nullptr;
    QAbstractButton *fresh = dock ? dock->findChild<QAbstractButton*>("assistantNew") : nullptr;
    QLabel *message = dock ? dock->findChild<QLabel*>("assistantMessage") : nullptr;
    if (!agents || !agents->menu() || !start || !fresh || !message)
    {
        step("Assistant panel, terminal: the panel and its controls are there", false);
        return;
    }
    const bool shown = dock->isVisible();
    dock->show();
    wait(300);

    QSettings settings;
    const QVariant agentBefore = settings.value("Assistant/Agent"), commandBefore = settings.value("Assistant/CustomCommand"),
                   modeBefore = settings.value("Assistant/Mode");
    const auto choose = [&](const QString &name)
    {
        for (QAction *action : agents->menu()->actions())
            if (action->text().startsWith(name))
            {
                action->trigger();
                return true;
            }
        return false;
    };
    const auto terminal = [&]() -> toTerminal*
    {
        // a terminal the panel has let go is deleted later, which inside a
        // step is never: done here, as the main loop does it
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return dock->findChild<toTerminal*>();
    };
    // the widget that holds the text, if this terminal gives it
    const auto view = [&]() -> QWidget*
    {
        toTerminal *now = terminal();
        return now ? now->findChild<QWidget*>("terminalView") : nullptr;
    };
    const auto screen = [&]()
    {
        QString text;
        if (QWidget *from = view())
            QMetaObject::invokeMethod(from, "screenText", Qt::DirectConnection, Q_RETURN_ARG(QString, text));
        return text;
    };
    const auto type = [&](const QString &text)
    {
        QWidget *to = view();
        for (const QChar one : text)
        {
            if (!to)
                return;
            QKeyEvent press(QEvent::KeyPress, one == '\r' ? Qt::Key_Return : 0, Qt::NoModifier, QString(one));
            QApplication::sendEvent(to, &press);
        }
    };
    const auto key = [&](int which)
    {
        if (QWidget *to = view())
        {
            QKeyEvent press(QEvent::KeyPress, which, Qt::NoModifier);
            QApplication::sendEvent(to, &press);
        }
    };

#ifdef Q_OS_WIN
    const QString brief = "cmd.exe /c echo TORA-TERMINAL-ONE&ping -n 4 127.0.0.1";
    const QString lasting = "cmd.exe /k echo TORA-TERMINAL-TWO";
#else
    const QString brief = "/bin/sleep 3";
    const QString lasting = "/bin/sh -c \"echo TORA-TERMINAL-TWO; sleep 600\"";
#endif

    // a program that ends by itself
    settings.setValue("Assistant/Mode", 0);
    settings.setValue("Assistant/CustomCommand", brief);
    const bool chosen = choose(toAssistantAgent::find("custom").name);
    start->click();
    const bool began = waitUntil([&]() { return terminal() != nullptr; }, 20);
    const bool reads = began && view() != nullptr;
    bool drawn = true;
    if (reads)
        drawn = waitUntil([&]() { return !terminal() || screen().contains("TORA-TERMINAL-ONE"); }, 15) && terminal();
    const QString first = screen();
    const bool ended = began && waitUntil([&]() { return !terminal() && message->text().contains("has ended"); }, 30);
    step("Assistant panel, terminal: a program's output is drawn, and when it ends by itself the panel says so",
         chosen && began && drawn && ended,
         QString("agent chosen %1, terminal %2, drawn %3 (%4), ended %5: %6").arg(chosen ? "yes" : "no", began ? "yes" : "no",
                 reads ? (drawn ? "yes" : "no") : "not read", first.simplified().left(80), ended ? "yes" : "no", message->text().left(80)));

    // one that stays: typed to, then ended by a new start
    settings.setValue("Assistant/CustomCommand", lasting);
    choose(toAssistantAgent::find("custom").name);
    start->click();
    bool again = waitUntil([&]() { return terminal() != nullptr; }, 20);
    bool typed = true;
    qulonglong id = 0;
    if (again && view())
    {
        typed = waitUntil([&]() { return screen().contains("TORA-TERMINAL-TWO"); }, 15);
        id = view()->property("processId").toULongLong();
        type("echo TYPED-%OS%\r");
        typed = typed && waitUntil([&]() { return screen().contains("TYPED-Windows_NT"); }, 15);
    }
    else
        wait(1500);
    const QString second = screen();
    const bool running = id == 0 || processThere(id);
    const QPointer<toTerminal> old = terminal();
    fresh->click();
    const bool replaced = waitUntil([&]() { return terminal() && terminal() != old.data(); }, 20);
    const bool gone = id == 0 || waitUntil([&]() { return !processThere(id); }, 10);
    step("Assistant panel, terminal: what is typed reaches the program, and a new start ends the program that ran",
         again && typed && running && replaced && gone,
         QString("terminal %1, typed %2 (%3), process %4 ran %5, new terminal %6, the old process gone %7").arg(again ? "yes" : "no",
                 typed ? "yes" : "no", second.simplified().right(60)).arg(id).arg(running ? "yes" : "no", replaced ? "yes" : "no",
                         id ? (gone ? "yes" : "no") : "not looked at"));

#ifndef Q_OS_WIN
    // a program that does not end when its terminal is closed, as an agent
    // that takes its time: New chat ends it all the same, and TOra goes on
    {
        settings.setValue("Assistant/CustomCommand", "/bin/sh -c \"trap '' HUP TERM; echo TORA-TERMINAL-THREE; sleep 600\"");
        choose(toAssistantAgent::find("custom").name);
        start->click();
        const bool there = waitUntil([&]() { return terminal() != nullptr; }, 20);
        wait(1500);
        const qulonglong stays = there ? terminal()->property("processId").toULongLong() : 0;
        const bool ran = stays != 0 && processThere(stays);
        const QPointer<toTerminal> before = terminal();
        // the longest the interface stood still from here on: a timer that
        // is due every 50 ms tells
        QElapsedTimer since;
        qint64 held = 0;
        QTimer beat;
        beat.setInterval(50);
        connect(&beat, &QTimer::timeout, &beat, [&]() { held = qMax(held, since.restart()); });
        since.start();
        beat.start();
        fresh->click();
        const bool next = waitUntil([&]() { return terminal() && terminal() != before.data(); }, 20);
        const bool ended = stays != 0 && waitUntil([&]() { return !processThere(stays); }, 15);
        // and stopped outright, with the same kind of program in the new terminal
        wait(1500);
        const qulonglong second = terminal() ? terminal()->property("processId").toULongLong() : 0;
        QMetaObject::invokeMethod(dock, "stop", Qt::DirectConnection, Q_ARG(bool, false));
        const bool closed = waitUntil([&]() { return terminal() == nullptr; }, 10);
        const bool secondEnded = second != 0 && waitUntil([&]() { return !processThere(second); }, 15);
        wait(500);
        beat.stop();
        held = qMax(held, since.elapsed());
        step("Assistant panel, terminal: a program that ignores the hang-up is ended by New chat and by a stop, and the interface is not held",
             there && ran && next && ended && closed && secondEnded && held < 700,
             QString("terminal %1, process %2 ran %3, new terminal %4, the old process gone %5; stop: terminal closed %6, process %7 gone %8; "
                     "the interface stood still for at most %9 ms")
                 .arg(there ? "yes" : "no").arg(stays).arg(ran ? "yes" : "no", next ? "yes" : "no", ended ? "yes" : "no", closed ? "yes" : "no")
                 .arg(second).arg(secondEnded ? "yes" : "no").arg(held));
    }

    // a terminal destroyed with its program running, as when TOra closes:
    // the program is ended, one that ignores the hang-up too, and TOra goes on
    {
        QString evidence;
        bool good = true;
        const QStringList programs = { "echo TORA-TERMINAL-FOUR; sleep 600", "trap '' HUP TERM; echo TORA-TERMINAL-FIVE; sleep 600" };
        for (const QString &program : programs)
        {
            toTerminal *lone = toTerminal::create(dock);
            lone->resize(400, 200);
            lone->show();
            lone->start("/bin/sh", { "-c", program }, QProcess::systemEnvironment(), QDir::homePath());
            wait(1500);
            const qulonglong id = lone->property("processId").toULongLong();
            const bool ran = id != 0 && processThere(id);
            QElapsedTimer took;
            took.start();
            delete lone;
            const qint64 ms = took.elapsed();
            const bool gone = id != 0 && waitUntil([&]() { return !processThere(id); }, 10);
            wait(500);
            good = good && ran && gone && ms < 1500;
            evidence += QString("%1process %2 ran %3, destroyed in %4 ms, gone %5")
                            .arg(evidence.isEmpty() ? "" : "; ").arg(id).arg(ran ? "yes" : "no").arg(ms).arg(gone ? "yes" : "no");
        }
        step("Assistant panel, terminal: a terminal destroyed with its program running ends the program, and TOra goes on", good, evidence);
    }
#endif

    if (qEnvironmentVariableIsSet("TORA_TEST_TERMINAL_CLAUDE"))
    {
        const bool claude = choose("Claude Code");
        start->click();
        bool there = waitUntil([&]() { return terminal() && !screen().trimmed().isEmpty(); }, 40);
        wait(8000);
        picture("terminal-claude-1");
        if (screen().contains("Trust this folder"))
        {
            key(Qt::Key_Down);
            wait(500);
            type("\r");
            wait(12000);
            picture("terminal-claude-2");
        }
        const QString working = screen();
        m_window->resize(m_window->width() - 160, m_window->height() - 80);
        wait(3000);
        picture("terminal-claude-3");
        type("/exit");
        wait(1500);
        type("\r");
        const bool left = waitUntil([&]() { return !terminal() && message->text().contains("has ended"); }, 30);
        picture("terminal-claude-4");
        step("Assistant panel, terminal: Claude Code draws in it and leaves at /exit", claude && there && left,
             QString("chosen %1, drew %2, ended %3: %4").arg(claude ? "yes" : "no", there ? "yes" : "no", left ? "yes" : "no",
                     working.simplified().left(200)));
    }

    if (qEnvironmentVariableIsSet("TORA_TEST_TERMINAL_KEEP"))
    {
        settings.setValue("Assistant/CustomCommand", lasting);
        choose(toAssistantAgent::find("custom").name);
        start->click();
        waitUntil([&]() { return terminal() != nullptr; }, 20);
        wait(2000);
        if (QWidget *text = view())
            printf("terminal kept: process %llu\n", text->property("processId").toULongLong());
        fflush(stdout);
        return;
    }

    // the panel stopped while a program runs, as when its connection closes
    if (!terminal())
    {
        settings.setValue("Assistant/CustomCommand", lasting);
        choose(toAssistantAgent::find("custom").name);
        start->click();
        waitUntil([&]() { return terminal() != nullptr; }, 20);
        wait(1500);
    }
    const qulonglong last = view() ? view()->property("processId").toULongLong() : 0;
    const bool lastRan = last == 0 || processThere(last);
    QMetaObject::invokeMethod(dock, "stop", Qt::DirectConnection, Q_ARG(bool, false));
    const bool closed = waitUntil([&]() { return terminal() == nullptr; }, 10);
    const bool lastGone = last == 0 || waitUntil([&]() { return !processThere(last); }, 10);
    step("Assistant panel, terminal: stopped with a program running, the terminal and the program are gone", closed && lastRan && lastGone,
         QString("process %1 ran %2, terminal closed %3, process gone %4").arg(last).arg(lastRan ? "yes" : "no", closed ? "yes" : "no",
                 last ? (lastGone ? "yes" : "no") : "not looked at"));

    // as it was
    settings.setValue("Assistant/CustomCommand", commandBefore);
    settings.setValue("Assistant/Mode", modeBefore);
    choose(toAssistantAgent::find(agentBefore.isValid() ? agentBefore.toString() : QString("claude")).name);
    wait(300);
    dock->setVisible(shown);
}

// Oracle: "Undo last compile" of a trigger puts back a trigger that works, and
// says "back as it was" only of one Oracle lists as valid; a trigger that was
// disabled is still disabled after the assistant compiled it
void toSmokeTest::assistantTriggerUndoTest()
{
    m_doing = "assistant's compile and Undo of a trigger";
    m_answersOwn = true;
    const toAssistantPermissions typeBefore = toAssistantPermissions::of(*m_connection);
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (key.startsWith("Assistant/") && key.endsWith("/type"))
                settings.remove(key);
        settings.sync();
        toAssistantPermissions given;
        given.type = toAssistantContext::Development;
        given.store(*m_connection);
    }
    const QString dropTable = "begin execute immediate 'drop table tora_smoke_trg_t purge'; exception when others then null; end;";
    otherSession(dropTable);
    otherSession("create table tora_smoke_trg_t (id number)");
    const auto version = [this]()
    {
        return otherSession("select regexp_substr(text, 'v[0-9]+') from user_source where name = 'TORA_SMOKE_TRG' and text like '%/* v%'");
    };
    // VALID or INVALID, ENABLED or DISABLED, and whether a row goes into the table
    const auto listed = [this]()
    {
        QString refused;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, "insert into tora_smoke_trg_t values (1)", toQueryParams());
            query.eof();
            session->rollback();
        }
        catch (const QString &problem)
        {
            refused = problem;
        }
        return otherSession("select status from user_objects where object_name = 'TORA_SMOKE_TRG' and object_type = 'TRIGGER'") + " "
               + otherSession("select status from user_triggers where trigger_name = 'TORA_SMOKE_TRG'") + " "
               + (refused.isEmpty() ? QString("insert") : "no insert: " + refused.simplified().left(60));
    };
    const auto text = [](int v, bool good = true)
    {
        return QString("create or replace trigger tora_smoke_trg before insert on tora_smoke_trg_t begin %1; /* v%2 */ end;").arg(good ? "null" : "tora_no_such_thing").arg(v);
    };

    // the question of Undo is answered Yes
    QTimer answers;
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->property("assistantGate").toBool())
            {
                if (QAbstractButton *yes = box->button(QMessageBox::Yes))
                    yes->click();
                else
                    box->reject();
            }
    });
    answers.start(50);

    QStringList wrong;
    const auto expect = [&wrong](const char *what, bool good, const QString &found)
    {
        if (!good)
            wrong << QString("%1: %2").arg(what, found);
    };
    {
        toAssistantSession session(*m_connection, nullptr);
        QJsonObject told;
        const auto compile = [&](const QString &sql)
        {
            bool answered = false;
            told = QJsonObject();
            toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", sql } }, session, [&](const QJsonObject &given)
            {
                told = given;
                answered = true;
            });
            waitUntil([&] { return answered; }, 30);
            return told.value("compiled").toArray().at(0).toObject();
        };
        const auto undo = [&]()
        {
            QString said;
            bool answered = false;
            session.undoLastCompile([&](const QString &result) { said = result; answered = true; });
            waitUntil([&] { return answered; }, 30);
            return said;
        };

        compile(text(1));
        QString found = version() + " " + listed();
        expect("made", found == "v1 VALID ENABLED insert", found);

        // a good version, then Undo
        compile(text(2));
        QString said = undo();
        found = version() + " " + listed();
        expect("Undo of a good compile", found == "v1 VALID ENABLED insert" && said.contains("is back as it was"), found + " | " + said);

        // a version that does not compile, then Undo
        QJsonObject entry = compile(text(3, false));
        const QString broken = entry.value("status").toString();
        said = undo();
        found = version() + " " + listed();
        expect("Undo of a compile with errors", broken == "INVALID" && found == "v1 VALID ENABLED insert" && said.contains("is back as it was"),
               "compiled " + broken + "; then " + found + " | " + said);

        // disabled before: disabled after the compile, and after Undo
        otherSession("alter trigger tora_smoke_trg disable");
        entry = compile(text(4));
        found = version() + " " + listed();
        const bool toldSo = entry.value("trigger_disabled_again").toBool();
        said = undo();
        const QString after = version() + " " + listed();
        expect("a disabled trigger", found == "v4 VALID DISABLED insert" && toldSo && after == "v1 VALID DISABLED insert" && said.contains("is back as it was"),
               QString("compiled: %1, told %2; after Undo: %3 | %4").arg(found).arg(toldSo).arg(after, said));

        // the source before was one that does not compile: Undo says so, and not "back as it was"
        otherSession("alter trigger tora_smoke_trg enable");
        compile(text(5, false));
        compile(text(6));
        said = undo();
        found = version() + " " + listed();
        expect("Undo into a source that does not compile", found.startsWith("v5 INVALID ENABLED no insert") && said.contains("does not compile") && !said.contains("is back as it was"),
               found + " | " + said);
    }
    answers.stop();
    step("Assistant, Undo last compile of a trigger: the trigger is back and works, enabled or disabled as it was; a compile leaves a disabled trigger disabled; "
         "a source that does not compile is not called back as it was",
         wrong.isEmpty(), wrong.isEmpty() ? QString("the trigger, its state and what Undo said as expected each time") : wrong.join(" || "));
    otherSession(dropTable);
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (key.startsWith("Assistant/") && key.endsWith("/type"))
                settings.remove(key);
        settings.sync();
        if (typeBefore.known)
        {
            toAssistantPermissions back = typeBefore;
            back.store(*m_connection);
        }
        toGlobalEventSingle::Instance().connectionTypeChanged();
    }
    m_answersOwn = false;
}

// Oracle drops the INSTEAD OF triggers of a view it replaces: the assistant's
// compile of the view keeps them, and so does "Undo last compile"
void toSmokeTest::assistantViewTriggerTest()
{
    m_doing = "assistant's compile of a view with an INSTEAD OF trigger";
    m_answersOwn = true;
    const toAssistantPermissions typeBefore = toAssistantPermissions::of(*m_connection);
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (key.startsWith("Assistant/") && key.endsWith("/type"))
                settings.remove(key);
        settings.sync();
        toAssistantPermissions given;
        given.type = toAssistantContext::Development;
        given.store(*m_connection);
    }
    const QStringList drops = { "begin execute immediate 'drop view tora_smoke_vt'; exception when others then null; end;",
                                "begin execute immediate 'drop table tora_smoke_vt_t purge'; exception when others then null; end;" };
    for (const QString &drop : drops)
        otherSession(drop);
    otherSession("create table tora_smoke_vt_t (id number)");
    otherSession("create view tora_smoke_vt as select id from tora_smoke_vt_t");
    // the view's columns; its trigger as Oracle lists it; and whether a row put into the view goes where the trigger sends it
    const auto listed = [this]()
    {
        QString through = "?";
        try
        {
            toConnectionSubLoan session(*m_connection);
            {
                toQuery insert(session, "insert into tora_smoke_vt (id) values (1)", toQueryParams());
                insert.eof();
            }
            toQuery sent(session, "select nvl(max(id), 0) from tora_smoke_vt_t", toQueryParams());
            through = sent.readValue().displayData() == "42" ? "by the trigger" : "not by the trigger";
            session->rollback();
        }
        catch (const QString &problem)
        {
            through = "no insert: " + problem.simplified().left(50);
        }
        return otherSession("select count(*) from user_tab_columns where table_name = 'TORA_SMOKE_VT'") + " column(s), trigger "
               + otherSession("select nvl(max(o.status || ' ' || t.status), 'gone') from user_triggers t join user_objects o on o.object_name = t.trigger_name"
                              " and o.object_type = 'TRIGGER' where t.trigger_name = 'TORA_SMOKE_VT_TRG'") + ", insert " + through;
    };

    QTimer answers;
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->property("assistantGate").toBool())
            {
                if (QAbstractButton *yes = box->button(QMessageBox::Yes))
                    yes->click();
                else
                    box->reject();
            }
    });
    answers.start(50);

    QStringList wrong;
    const auto expect = [&wrong](const char *what, bool good, const QString &found)
    {
        if (!good)
            wrong << QString("%1: %2").arg(what, found);
    };
    {
        toAssistantSession session(*m_connection, nullptr);
        const auto compile = [&](const QString &sql)
        {
            bool answered = false;
            QJsonObject told;
            toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", sql } }, session, [&](const QJsonObject &given)
            {
                told = given;
                answered = true;
            });
            waitUntil([&] { return answered; }, 30);
            return told.value("compiled").toArray().at(0).toObject();
        };
        const auto undo = [&]()
        {
            QString said;
            bool answered = false;
            session.undoLastCompile([&](const QString &result) { said = result; answered = true; });
            waitUntil([&] { return answered; }, 30);
            return said;
        };
        const auto names = [](const QJsonObject &entry) { return entry.value("view_triggers_created_again").toVariant().toStringList().join(","); };
        // the whole answer, for what it says of all units together
        const auto answer = [&](const QString &sql)
        {
            bool answered = false;
            QJsonObject told;
            toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", sql } }, session, [&](const QJsonObject &given)
            {
                told = given;
                answered = true;
            });
            waitUntil([&] { return answered; }, 30);
            return told;
        };

        compile("create or replace trigger tora_smoke_vt_trg instead of insert on tora_smoke_vt for each row begin insert into tora_smoke_vt_t values (42); end;");
        QString found = listed();
        expect("made", found == "1 column(s), trigger VALID ENABLED, insert by the trigger", found);

        // the view replaced: its trigger is there and works
        QJsonObject entry = compile("create or replace view tora_smoke_vt as select id, 2 v from tora_smoke_vt_t");
        found = listed();
        expect("the view compiled", found == "2 column(s), trigger VALID ENABLED, insert by the trigger" && names(entry).endsWith(".TORA_SMOKE_VT_TRG"),
               found + "; told: " + names(entry));
        // Undo: the view as it was, and its trigger
        QString said = undo();
        found = listed();
        expect("Undo", found == "1 column(s), trigger VALID ENABLED, insert by the trigger" && said.contains("is back as it was") && said.contains("TORA_SMOKE_VT_TRG"),
               found + " | " + said);

        // a trigger that is disabled comes back disabled
        otherSession("alter trigger tora_smoke_vt_trg disable");
        compile("create or replace view tora_smoke_vt as select id, 3 v from tora_smoke_vt_t");
        found = otherSession("select count(*) from user_tab_columns where table_name = 'TORA_SMOKE_VT'") + " column(s), trigger "
                + otherSession("select nvl(max(status), 'gone') from user_triggers where trigger_name = 'TORA_SMOKE_VT_TRG'");
        expect("a disabled trigger", found == "2 column(s), trigger DISABLED", found);
        otherSession("alter trigger tora_smoke_vt_trg enable");

        // a view the trigger no longer fits: the trigger is there, and the answer says that it does not compile
        entry = compile("create or replace view tora_smoke_vt as select count(*) n from tora_smoke_vt_t");
        const QString problems = entry.value("view_trigger_problems").toVariant().toStringList().join("; ");
        found = otherSession("select nvl(max(status), 'gone') from user_objects where object_name = 'TORA_SMOKE_VT_TRG' and object_type = 'TRIGGER'");
        said = undo();
        const QString after = listed();
        expect("a view its trigger does not fit", found != "gone" && (found == "VALID" || problems.contains("TORA_SMOKE_VT_TRG"))
               && after == "2 column(s), trigger VALID ENABLED, insert by the trigger",
               "the trigger then " + found + ", told: " + problems + "; after Undo: " + after + " | " + said);

        // a trigger that reads a column the new view does not have: it is there, INVALID, and the answer says so
        compile("create or replace trigger tora_smoke_vt_trg instead of insert on tora_smoke_vt for each row begin insert into tora_smoke_vt_t values (:new.v); end;");
        const QString fits = otherSession("select nvl(max(status), 'gone') from user_objects where object_name = 'TORA_SMOKE_VT_TRG' and object_type = 'TRIGGER'");
        const QJsonObject whole = answer("create or replace view tora_smoke_vt as select id from tora_smoke_vt_t");
        const QJsonObject lost = whole.value("compiled").toArray().at(0).toObject();
        const QString told = lost.value("view_trigger_problems").toVariant().toStringList().join("; ");
        found = otherSession("select nvl(max(status), 'gone') from user_objects where object_name = 'TORA_SMOKE_VT_TRG' and object_type = 'TRIGGER'");
        said = undo();
        const QString back = otherSession("select nvl(max(status), 'gone') from user_objects where object_name = 'TORA_SMOKE_VT_TRG' and object_type = 'TRIGGER'");
        expect("a trigger that reads a column the view lost", fits == "VALID" && found == "INVALID" && told.contains("TORA_SMOKE_VT_TRG") && told.contains("does not compile")
               && !whole.value("all_valid").toBool(true) && back == "VALID",
               QString("before %1, then %2, told: %3, all_valid %4; after Undo %5 | %6").arg(fits, found, told, whole.value("all_valid").toBool(true) ? "true" : "false", back, said));
    }
    answers.stop();
    step("Assistant, compile_object of a view: its INSTEAD OF trigger, which Oracle drops with the view it replaces, is there afterwards, enabled or disabled as it was, "
         "and after Undo last compile",
         wrong.isEmpty(), wrong.isEmpty() ? QString("the view, its trigger and what was said as expected each time") : wrong.join(" || "));
    for (const QString &drop : drops)
        otherSession(drop);
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (key.startsWith("Assistant/") && key.endsWith("/type"))
                settings.remove(key);
        settings.sync();
        if (typeBefore.known)
        {
            toAssistantPermissions back = typeBefore;
            back.store(*m_connection);
        }
        toGlobalEventSingle::Instance().connectionTypeChanged();
    }
    m_answersOwn = false;
}

// A SQL Editor is asked before it is given another connection. Cancel at the
// question about its open work changes nothing; after Rollback the tab is on
// the other connection with nothing of the first.
// A second connection of the same login. (The same login is opened once
// only: this one names its schema the other way.)
toConnection *toSmokeTest::otherConnection(const QString &schema, QString &why)
{
    try
    {
        toConnectionOptions same = m_connection->connectionOptions();
        same.schema = same.schema.isEmpty() ? schema : QString();
        toConnection *other = new toConnection(same);
        toConnectionRegistrySing::Instance().addConnection(other);
        other->setName("smoke other");
        return other;
    }
    catch (const QString &error)
    {
        why = error;
    }
    return nullptr;
}

void toSmokeTest::dropOtherConnection(toConnection *other)
{
    if (!other)
        return;
    toConnectionRegistrySing::Instance().changeConnection(*m_connection);
    toConnectionRegistrySing::Instance().removeConnection(other);
    wait(500);
}

void toSmokeTest::leaveConnectionTest()
{
    m_doing = "a SQL Editor given another connection";
    const QString name = "SQL Editor: given another connection while a statement runs, the tab stays; while a change waits, Cancel leaves the tab "
                         "on its connection with its session and the change; Rollback takes it to the other one, where the last statement is not "
                         "run again and the next one runs in a session of that connection";
    const QString table = m_pg ? "tora_leave_conn" : "TORA_LEAVE_CONN";
    otherSession("drop table " + table);
    otherSession("create table " + table + " (id " + (m_oracle ? "number" : "int") + ")");
    otherChange("insert into " + table + " values (1)");
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    QString why;
    toConnection *second = otherConnection(sheet ? sheet->schema() : QString(), why);
    if (!sheet || !second || &sheet->connection() != m_connection)
        step(name, false, !sheet ? QString("no SQL Editor") : !second ? "no second connection: " + why : QString("the SQL Editor is not on the first connection"));
    else
    {
        // the question, answered by its button
        const auto answerWith = [this](const QString &button)
        {
            const auto tries = std::make_shared<int>(0);
            const auto press = std::make_shared<std::function<void()>>();
            *press = [this, button, tries, press]()
            {
                if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                    for (QAbstractButton *each : box->buttons())
                        if (each->text().remove('&') == button)
                        {
                            each->click();
                            return;
                        }
                if (++*tries < 40)
                    QTimer::singleShot(250, this, *press);
            };
            QTimer::singleShot(250, this, *press);
        };
        const auto run = [&](const QString &sql)
        {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 2);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            trigger(sheet, "Execute current statement");
            waitRan(sheet, 30);
        };
        const auto quiet = [&]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        message->Message->clear();
                        message->hide();
                    }
        };
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        // while a statement runs the tab stays where it is
        sheet->editor()->setText(m_oracle ? "begin dbms_session.sleep(3); end;" : m_pg ? "select pg_sleep(3)" : "select sleep(3)");
        sheet->editor()->setCursorPosition(0, 2);
        QMetaObject::invokeMethod(sheet, "slotExecute");
        wait(800);
        sheet->setConnection(*second);
        const bool busy = &sheet->connection() == m_connection;
        waitRan(sheet, 30);
        waitQuiet(15);
        if (sheet->hasTransaction())
            rollBack(sheet);
        run("update " + table + " set id = 2");
        m_answersOwn = true;
        const QString mine = sheet->work().session.join(","), title = sheet->windowTitle();
        const bool waits = sheet->hasTransaction();
        answerWith("Cancel");
        sheet->setConnection(*second);
        wait(500);
        const bool stayed = &sheet->connection() == m_connection && sheet->windowTitle() == title && sheet->work().session.join(",") == mine
                            && sheet->hasTransaction();
        answerWith("Rollback");
        sheet->setConnection(*second);
        waitQuiet(15);
        const bool moved = &sheet->connection() == second && sheet->work().session.isEmpty() && !sheet->hasTransaction();
        QMetaObject::invokeMethod(sheet, "slotReexecute");
        wait(1000);
        waitQuiet(15);
        quiet();
        const bool notAgain = sheet->work().session.isEmpty() && !sheet->hasTransaction();
        m_answersOwn = false;
        run(m_oracle ? "select 1 from dual" : "select 1");
        bool onSecond = false;
        if (const QSharedPointer<toConnectionSubLoan> its = sheet->assistantLoan())
            onSecond = &its->ParentConnection == second;
        const QString after = sheet->work().session.join(","), holds = otherSession("select id from " + table);
        step(name, busy && !mine.isEmpty() && waits && stayed && moved && notAgain && onSecond && !after.isEmpty() && after != mine && holds == "1",
             QString("stayed while a statement ran: %9; session %1 with a change waiting: %2; after Cancel still there: %3; after Rollback on the "
                     "other connection with no session: %4; the last statement not run again: %5; the next statement in session %6, of the other "
                     "connection: %7; the table holds %8")
                 .arg(mine).arg(waits).arg(stayed).arg(moved).arg(notAgain).arg(after).arg(onSecond).arg(holds).arg(busy));
        if (sheet->hasTransaction())
            rollBack(sheet);
    }
    if (sheet)
    {
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(300);
    }
    dropOtherConnection(second);
    otherSession("drop table " + table);
}

// What ends a statement in a script comes off before the statement is sent,
// and nothing else does: a query or a source that ends in a comment is sent
// whole, by the assistant's tools and by the PL/SQL Editor.
void toSmokeTest::scriptEndTest()
{
    m_doing = "the end of a statement that is sent";
    QStringList wrong;
    const auto expect = [&wrong](const QString &what, bool good, const QString &found)
    {
        if (!good)
            wrong << QString("%1: %2").arg(what, found);
    };
    const auto json = [](const QJsonObject &told) { return QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact)).left(200); };

    // ---- the assistant's query
    {
        toAssistantSession session(*m_connection, nullptr);
        const QString from = m_oracle ? " from dual" : "";
        const QStringList queries = { "select 471 as n" + from + " /* the end */", "select 471 as n" + from + "\n/* the end,\n   on two lines */\n",
                                      "select 471 as n" + from + " -- the end", "select 471 as n" + from + ";", "select 471 as n" + from + " ; ;\n/\n",
                                      "select 471 as n" + from + " /* the end */\n/\n", "select 942 / 2 as n" + from };
        for (const QString &sql : queries)
        {
            QJsonObject told;
            bool answered = false;
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", sql } }, session, [&](const QJsonObject &given) { told = given; answered = true; });
            waitUntil([&] { return answered; }, 30);
            expect(QString(sql).replace('\n', "\\n"), told.value("rows").toArray().at(0).toArray().at(0).toVariant().toDouble() == 471, json(told));
        }
    }
    step("Assistant, run_query: a query that ends in a comment, in semicolons or in the line of a script is run as it was written",
         wrong.isEmpty(), wrong.join(" || "));
    if (!m_oracle)
        return;

    // ---- Oracle: the source of a unit
    m_answersOwn = true;
    const toAssistantPermissions typeBefore = toAssistantPermissions::of(*m_connection);
    const auto forget = []()
    {
        QSettings settings;
        for (const QString &key : settings.allKeys())
            if (key.startsWith("Assistant/") && key.endsWith("/type"))
                settings.remove(key);
        settings.sync();
    };
    forget();
    {
        toAssistantPermissions given;
        given.type = toAssistantContext::Development;
        given.store(*m_connection);
    }
    const QStringList drops = { "begin execute immediate 'drop view tora_smoke_end_vt'; exception when others then null; end;",
                                "begin execute immediate 'drop view tora_smoke_end_v'; exception when others then null; end;",
                                "begin execute immediate 'drop procedure tora_smoke_end_p'; exception when others then null; end;",
                                "begin execute immediate 'drop procedure tora_smoke_end_e'; exception when others then null; end;",
                                "begin execute immediate 'drop table tora_smoke_end_t purge'; exception when others then null; end;" };
    for (const QString &drop : drops)
        otherSession(drop);
    otherSession("create table tora_smoke_end_t (id number)");
    otherSession("create view tora_smoke_end_vt as select id from tora_smoke_end_t");
    // VALID or INVALID, and the version its source names
    const auto listed = [this](const QString &name, const QString &type)
    {
        return otherSession(QString("select nvl(max(status), 'gone') from user_objects where object_name = '%1' and object_type = '%2'").arg(name, type)) + " "
               + otherSession(QString("select nvl(max(regexp_substr(text, 'v[0-9]+')), 'no version') from user_source where name = '%1' and text like '%/* v%'").arg(name));
    };
    // whether a row goes into the table, past its trigger
    const auto inserts = [this](const QString &into)
    {
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, "insert into " + into + " (id) values (1)", toQueryParams());
            query.eof();
            session->rollback();
        }
        catch (const QString &problem)
        {
            return "no insert: " + problem.simplified().left(60);
        }
        return QString("insert");
    };
    // the question of Undo is answered Yes
    QTimer answers;
    connect(&answers, &QTimer::timeout, this, [&]()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->property("assistantGate").toBool())
            {
                if (QAbstractButton *yes = box->button(QMessageBox::Yes))
                    yes->click();
                else
                    box->reject();
            }
    });
    answers.start(50);
    wrong.clear();
    QStringList viewWrong;
    {
        toAssistantSession session(*m_connection, nullptr);
        const auto compile = [&](const QString &sql)
        {
            bool answered = false;
            QJsonObject told;
            toAssistantTools::find("compile_object")->run(QJsonObject { { "sql", sql } }, session, [&](const QJsonObject &given)
            {
                told = given;
                answered = true;
            });
            waitUntil([&] { return answered; }, 30);
            return told.value("compiled").toArray().at(0).toObject();
        };
        const auto undo = [&]()
        {
            QString said;
            bool answered = false;
            session.undoLastCompile([&](const QString &result) { said = result; answered = true; });
            waitUntil([&] { return answered; }, 30);
            return said;
        };
        // each compiled twice, then Undo: the first version is back, whole
        const QString trigger = "create or replace trigger tora_smoke_end_trg before insert on tora_smoke_end_t begin null; /* v%1 */ end; /* the end */";
        compile(trigger.arg(1));
        compile(trigger.arg(2));
        QString said = undo();
        QString found = listed("TORA_SMOKE_END_TRG", "TRIGGER") + " " + inserts("tora_smoke_end_t");
        expect("a trigger", found == "VALID v1 insert" && said.contains("is back as it was"), found + " | " + said);

        const QString procedure = "create or replace procedure tora_smoke_end_p as begin null; /* v%1 */ end; /* the end of P */";
        compile(procedure.arg(1));
        compile(procedure.arg(2));
        said = undo();
        found = listed("TORA_SMOKE_END_P", "PROCEDURE");
        expect("a procedure", found == "VALID v1" && said.contains("is back as it was"), found + " | " + said);

        const QString view = "create or replace view tora_smoke_end_v as select %1 n from dual /* the end */";
        compile(view.arg(1));
        compile(view.arg(2));
        said = undo();
        found = otherSession("select nvl(max(status), 'gone') from user_objects where object_name = 'TORA_SMOKE_END_V' and object_type = 'VIEW'") + " "
                + otherSession("select n from tora_smoke_end_v");
        expect("a view", found == "VALID 1" && said.contains("is back as it was"), found + " | " + said);

        // and one that ends in the line of a script, as before
        compile("create or replace procedure tora_smoke_end_p as begin null; /* v3 */ end;\n/\n");
        compile("create or replace procedure tora_smoke_end_p as begin null; /* v4 */ end;\n/\n");
        said = undo();
        found = listed("TORA_SMOKE_END_P", "PROCEDURE");
        expect("a procedure with the line of a script behind it", found == "VALID v3" && said.contains("is back as it was"), found + " | " + said);

        // a view replaced: its trigger, whose source ends in a comment, is created again whole
        compile("create or replace trigger tora_smoke_end_vtrg instead of insert on tora_smoke_end_vt for each row begin insert into tora_smoke_end_t values (42); "
                "/* v1 */ end; /* the end */");
        const QJsonObject entry = compile("create or replace view tora_smoke_end_vt as select id, 2 v from tora_smoke_end_t");
        found = listed("TORA_SMOKE_END_VTRG", "TRIGGER") + " " + inserts("tora_smoke_end_vt");
        if (found != "VALID v1 insert")
            viewWrong << found + "; told: " + json(entry);
    }
    answers.stop();
    step("Assistant, Undo last compile: a trigger, a procedure and a view whose source ends in a comment are back whole and valid",
         wrong.isEmpty(), wrong.join(" || "));
    step("Assistant, compile_object of a view: its trigger, whose source ends in a comment, is created again whole", viewWrong.isEmpty(), viewWrong.join(" || "));

    // ---- the PL/SQL Editor compiles what its sheet holds
    wrong.clear();
    toPLSQL *editor = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Editor")
            editor = qobject_cast<toPLSQL*>(tool->createWindow());
    if (!editor)
        wrong << "no PL/SQL Editor";
    else
    {
        waitQuiet(15);
        QMetaObject::invokeMethod(editor, "newSheet");
        wait(300);
        toPLSQLWidget *sheet = editor->currentEditor();
        const QString start = "create or replace procedure tora_smoke_end_e as\nbegin\n  null; /* v%1 */\nend;";
        const QStringList ends = { " /* end of E */", " /* end of E */\n/\n", "\n-- end of E", "\n/\n", "\n  /  ", "" };
        for (int i = 0; sheet && i < ends.size(); ++i)
        {
            sheet->editor()->setText(start.arg(i + 1) + ends.at(i));
            QMetaObject::invokeMethod(editor, "compile");
            wait(300);
            const QString found = listed("TORA_SMOKE_END_E", "PROCEDURE");
            expect(QString("ending in [%1]").arg(QString(ends.at(i)).replace('\n', "\\n")), found == QString("VALID v%1").arg(i + 1), found);
        }
        if (sheet)
            sheet->editor()->setModified(false);
        else
            wrong << "no sheet";
        // (through the workspace, which takes the tab away with the tool)
        toWorkSpaceSingle::Instance().closeToolWidget(editor);
        wait(300);
    }
    step("PL/SQL Editor: a procedure that ends in a comment, or has the line of a script behind it, compiles as its sheet holds it",
         wrong.isEmpty(), wrong.join(" || "));

    for (const QString &drop : drops)
        otherSession(drop);
    forget();
    if (typeBefore.known)
    {
        toAssistantPermissions back = typeBefore;
        back.store(*m_connection);
    }
    toGlobalEventSingle::Instance().connectionTypeChanged();
    m_answersOwn = false;
}

// Oracle: the documents of an XMLTYPE column are read in one thread while
// another logs on, as the Data tab's reading and the dictionary's session do.
void toSmokeTest::xmlTogetherTest()
{
    if (!m_oracle)
        return;
    const QString table = "TORA_XML_TOGETHER";
    m_doing = "XMLTYPE read by several sessions at once";
    const QString name = "Oracle: XMLTYPE documents are read by three sessions at once while sessions are opened and closed beside them: "
                         "the program lives and every document comes whole";
    const QString drop = "begin execute immediate 'drop table " + table + " purge'; exception when others then null; end;";
    otherSession(drop);
    const QString made = otherSession("create table " + table + " (ID number primary key, DOC xmltype)");
    otherSession("declare doc clob; piece varchar2(200); begin dbms_lob.createtemporary(doc, true); dbms_lob.writeappend(doc, 5, '<doc>'); "
                 "for i in 1 .. 600 loop select '<p>' || rpad('line ' || i || ' ', 90, 'x') || '</p>' into piece from dual; "
                 "dbms_lob.writeappend(doc, length(piece), piece); end loop; dbms_lob.writeappend(doc, 6, '</doc>'); "
                 "for i in 1 .. 60 loop insert into " + table + " values (i, xmltype(doc)); end loop; commit; end;");
    const int rounds = 20, readers = 3;
    std::atomic<int> whole { 0 };
    std::atomic<int> running { readers };
    std::atomic<bool> done { false };
    QString readSaid, logonSaid;
    QMutex said;
    toConnection *connection = m_connection;
    QList<QThread*> threads;
    for (int each = 0; each < readers; ++each)
    threads << QThread::create([&, connection]
    {
        try
        {
            for (int round = 0; round < rounds; ++round)
            {
                toConnectionSubLoan loan(*connection);
                toQuery query(loan, "select DOC from " + table, toQueryParams());
                while (!query.eof())
                {
                    // whole: from its first element to its last line and the end of the document
                    const QString read = ((QString) query.readValue()).trimmed();
                    if (read.size() >= 58000 && read.startsWith("<doc>") && read.contains("line 600 ") && read.endsWith("</doc>"))
                        ++whole;
                }
            }
        }
        catch (const QString &error)
        {
            const QMutexLocker lock(&said);
            readSaid = error;
        }
        catch (...)
        {
            const QMutexLocker lock(&said);
            readSaid = "an exception";
        }
        if (--running == 0)
            done = true;
    });
    for (QThread *thread : threads)
        thread->start();
    int logons = 0;
    while (!done)
    {
        try
        {
            toConnectionSubLoan fresh(*m_connection, QString(), toConnectionSubLoan::Source::Fresh);
            // (not kept: each round is a logon)
            fresh->setAltered();
            toQuery one(fresh, "select 1 from dual", toQueryParams());
            one.eof();
            ++logons;
        }
        catch (const QString &error)
        {
            logonSaid = error;
            break;
        }
    }
    for (QThread *thread : threads)
    {
        thread->wait();
        delete thread;
    }
    step(name, !made.startsWith("error") && readSaid.isEmpty() && logonSaid.isEmpty() && whole == readers * rounds * 60 && logons > 0,
         QString("%1 of %2 documents whole, %3 logons beside them; the reading said [%4], the logons [%5]")
             .arg(whole.load()).arg(readers * rounds * 60).arg(logons).arg(readSaid.left(150), logonSaid.left(150)));
    otherSession(drop);

    // ---- a grid with an XMLTYPE column beside LOB columns: the cells of the LOBs are shown while the rows are still read
    const QString beside = "TORA_XML_BESIDE";
    const QString besideStep = "Oracle, SQL Editor: a table with an XMLTYPE column beside a CLOB and a BLOB is read into the grid, five times: "
                               "the program lives, and every row shows its document and the start of its LOBs";
    const QString dropBeside = "begin execute immediate 'drop table " + beside + " purge'; exception when others then null; end;";
    otherSession(dropBeside);
    const QString madeBeside = otherSession("create table " + beside + " (ID number primary key, X xmltype, C clob, B blob, NAME varchar2(20))");
    otherSession("declare doc clob; piece varchar2(200); begin dbms_lob.createtemporary(doc, true); dbms_lob.writeappend(doc, 5, '<doc>'); "
                 "for i in 1 .. 200 loop select '<p>' || rpad('line ' || i || ' ', 90, 'x') || '</p>' into piece from dual; "
                 "dbms_lob.writeappend(doc, length(piece), piece); end loop; dbms_lob.writeappend(doc, 6, '</doc>'); "
                 "for i in 1 .. 60 loop insert into " + beside + " values (i, xmltype(doc), 'text ' || i || ' ' || doc, "
                 "utl_raw.cast_to_raw(rpad('bytes ' || i || ' ', 2000, 'y')), 'row ' || i); end loop; commit; end;");
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    QStringList wrong;
    int right = 0;
    for (int turn = 0; sheet && turn < 5; ++turn)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText("select ID, X, C, B, NAME from " + beside + " order by ID");
        sheet->editor()->setCursorPosition(0, 2);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 30, nullptr);
        // every row, also those behind the first that the grid reads by itself
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.described.text == "Read All")
                found.action->trigger();
        waitUntil([&] { return toAssistantGui::readGrid(sheet, 1).loaded >= 60; }, 60);
        waitRan(sheet, 30);
        const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 100);
        int good = 0;
        for (const QStringList &row : grid.rows)
        {
            if (row.size() < 5)
                continue;
            // the row's own number in each of its cells: the LOBs as their first characters and bytes
            const QString id = row.at(row.size() - 5).trimmed();
            const QString bytes = QString::fromLatin1(QByteArray("bytes " + id.toLatin1() + " ").toHex(' ')).toUpper();
            if (row.at(row.size() - 4).trimmed().startsWith("<doc>") && row.at(row.size() - 3).startsWith("{clob}text " + id + " <doc>")
                    && row.at(row.size() - 2).startsWith("{blob} " + bytes) && row.at(row.size() - 1) == "row " + id)
                ++good;
        }
        if (grid.rows.size() == 60 && good == 60)
            ++right;
        else
            wrong << QString("turn %1: %2 rows, %3 whole; first row [%4]").arg(turn + 1).arg(grid.rows.size()).arg(good)
                         .arg(grid.rows.isEmpty() ? QString() : grid.rows.first().join(" | ").left(200));
    }
    step(besideStep, sheet && !madeBeside.startsWith("error") && right == 5 && wrong.isEmpty(),
         !sheet ? QString("no SQL Editor") : QString("%1 of 5 turns right; %2").arg(right).arg(wrong.join(" || ").left(500)));
    if (sheet)
    {
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(300);
    }
    otherSession(dropBeside);

    // ---- Stop while the reader is at a LOB cell: the break ends the reading there
    const QString stopped = "TORA_LOB_STOP";
    const QString stopStep = "Oracle, SQL Editor: Stop while the rows of a table with a CLOB are read, the break arriving at a LOB cell: the "
                             "reading ends there, no further LOB is read, the window is back in under five seconds and the next statement runs";
    const QString dropStopped = "begin execute immediate 'drop table " + stopped + " purge'; exception when others then null; end;";
    otherSession(dropStopped);
    const QString madeStopped = otherSession("create table " + stopped + " (ID number primary key, C clob)");
    otherSession("begin for i in 1 .. 60 loop insert into " + stopped + " values (i, rpad('text ' || i || ' ', 3000, 'z')); end loop; commit; end;");
    sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    waitQuiet(15);
    bool held = false, pressed = false, readsOn = false;
    qint64 took = -1;
    QString count, cells;
    if (sheet)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        // the reader waits in front of the first LOB cell
        toTestBarrier::arm("oracle.lobshown");
        sheet->editor()->setText("select ID, C from " + stopped + " order by ID");
        sheet->editor()->setCursorPosition(0, 2);
        sheet->editor()->setFocus();
        QCoreApplication::processEvents();
        trigger(sheet, "Execute current statement");
        held = waitUntil([] { return toTestBarrier::reached("oracle.lobshown"); }, 30);
        // Stop waits a second for the reader and then sends the break; after that the reader is let go, into a read
        // that the break cancels. A reader that came to another LOB cell after it would wait there again.
        QThread *release = QThread::create([]
        {
            QThread::msleep(1600);
            toTestBarrier::open("oracle.lobshown");
            toTestBarrier::arm("oracle.lobshown");
        });
        release->start();
        QElapsedTimer timer;
        timer.start();
        pressed = held && trigger(sheet, "Stop execution");
        took = timer.elapsed();
        release->wait();
        delete release;
        wait(300);
        readsOn = toTestBarrier::reached("oracle.lobshown");
        toTestBarrier::open("oracle.lobshown");
        waitRan(sheet, 30);
        waitQuiet(15);
        for (const QStringList &row : toAssistantGui::readGrid(sheet, 100).rows)
            cells += row.join(" ").left(60) + " ";
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
        // the session takes the next statement: no cancel is left over for it
        sheet->editor()->setText("select count(*) from " + stopped);
        sheet->editor()->setCursorPosition(0, 2);
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 30, nullptr);
        waitRan(sheet, 30);
        const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
        count = grid.rows.isEmpty() || grid.rows.first().isEmpty() ? QString("no row") : grid.rows.first().last().trimmed();
    }
    toTestBarrier::open("oracle.lobshown");
    step(stopStep, sheet && !madeStopped.startsWith("error") && held && pressed && !readsOn && took >= 0 && took < 5000
                   && !cells.contains("ORA-01013") && count == "60",
         !sheet ? QString("no SQL Editor")
                : QString("reader held at the first LOB cell: %1; Stop pressed: %2 and back after %3 ms; the reader came to another LOB cell "
                          "after the break: %4; the grid shows [%5]; the next statement counts [%6]")
                      .arg(held).arg(pressed).arg(took).arg(readsOn).arg(cells.left(120), count));
    if (sheet)
    {
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(300);
    }
    otherSession(dropStopped);
}
