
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <Qsci/qsciscintilla.h>
#include <QtCore/QBuffer>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFrame>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtGui/QDesktopServices>
#include "core/toquestion.h"
#include "core/tolook.h"
#include "flow/toflowshell.h"
#include "core/tobugreport.h"
#include "core/topasswordmask.h"
#include "core/tomissingrights.h"
#include "widgets/toresultschema.h"
#include <QtGui/QWheelEvent>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include "main/tomain.h"
#include "core/toicons.h"
#include "core/tosingletonimpl.h"
#include "main/topreferences.h"
#include "widgets/tobackgroundlabel.h"
#include "core/todocklet.h"
#include "core/toeditmenu.h"
#include "core/tofilemenu.h"
#include "widgets/toworkspace.h"
#include "core/toraversion.h"
#include "core/toconnectionprovider.h"
#include "core/toconnectionregistry.h"
#include "core/toconnectionoptions.h"
#include "widgets/todockbar.h"
#include "editor/tomemoeditor.h"
#include "widgets/toabout.h"
#include "tools/toworksheet.h"
#include "tools/tobrowser.h"
#include "core/toconfiguration.h"
#include "core/toglobalevent.h"
#include "core/toglobalconfiguration.h"
#include "core/todatabaseconfig.h"
#include "core/utils.h"
#include "core/tologger.h"
#include "core/toconf.h"
#include "core/toupdater.h"
#include "ts_log/tologgingwidget.h"
#include "editor/tosqltext.h"
#include "editor/toworksheettext.h"
#include "widgets/tosearch.h"


#include <QComboBox>
#include <QStatusBar>
#include <QMenuBar>
#include "widgets/tohelp.h"
#include "tomessage.h"
#include "tonewconnection.h"
#include "main/tometadataindexdialog.h"
#include "core/tometadataindexer.h"
#include <QProgressBar>
#include <QPushButton>
#include <cstdlib>

// a scroll of the mouse wheel over it changed a schema without a click
void toMainSchemaBox::wheelEvent(QWheelEvent *event)
{
    event->ignore();
}

toMain::toMain()
    : toMainWindow()
    , Workspace(toWorkSpaceSingle::Instance())
    , Connections(toConnectionRegistrySing::Instance())
    , fileMenu(toFileMenuSingle::Instance())
    , editMenu(toEditMenuSingle::Instance())      
    , Poll()
    , BackgroundLabel(new toBackgroundLabel(statusBar()))
    , loggingWidget(toLoggingWidgetSingle::Instance())
    , lastToolWidget(NULL)
{
    loggingWidget.setMaximumBlockCount(2000);
    loggingWidget.setCenterOnScroll(true);
    loggingWidget.setReadOnly(true);

    Workspace.setParent(this);
    setCentralWidget(&Workspace);

    Message = new toMessage(this);

    Poll.setBackgroundLabel(BackgroundLabel);

    // setup all QAction objects
    createActions();

    // create all menus
    createMenus();

    createToolbars();

    createStatusbar();

    createDocklets();

    // TOAPPNAME, "TOra3", names the settings and stays as it is; the title shows the product
    setWindowTitle("TOra " TORAVERSION);
    setWindowIcon(toIcons::application());

    restoreGeometry(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::MainWindowGeometry).toByteArray());
    const QByteArray savedState = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::MainWindowState).toByteArray();
    if (savedState.isEmpty())
    {
        // New profiles open Connections on the left and Assistant on the right.
        // Saved layouts take precedence.
        for (const auto docklets = toDocklet::docklets(); toDocklet *let : docklets)
        let->hide();
    }
    else
    {
        restoreState(savedState);
        // A layout saved under Flow has the main toolbars hidden (Flow has its own command row): this
        // run is built for another theme, which has only them.
        if (QSettings().value("Look/LayoutSavedUnder").toString() == QLatin1String("flow") && toLook::theme() != toLook::Theme::Flow)
            for (QToolBar *bar : { editToolbar, connectionToolbar, toolsToolbar })
                if (bar)
                    bar->show();
    }

    //enableConnectionActions(false);

    QString defName(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::DefaultTool).toString());
    for (ToolsRegistrySing::ObjectType::iterator k = ToolsRegistrySing::Instance().begin();
            k != ToolsRegistrySing::Instance().end();
            ++k)
    {
        if (defName.isEmpty())
        {
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::DefaultTool, QVariant(k.key()));
            defName = k.key();
        }
        k.value()->customSetup();
    }

    connect(&Poll, &QTimer::timeout, this, &toMain::checkCaching);

    // Connect this "main" window to global events dispatcher
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_addCustomMenu,
            this, &toMain::addCustomMenu);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_setCoordinates,
            this, &toMain::setCoordinates);
    // the place of the cursor is an editor's: gone when the keyboard is in a
    // grid or a list, or nowhere because the editor's page was left
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *old, QWidget *now)
    {
        if (!RowLabel || !ColumnLabel)
            return;
        if (!now)
        {
            if (!old || old->window() != this || old->isVisible())
                return;   // another program has the keyboard: the editor is still there
        }
        else if (now->window() != this)
            return;
        else if (QsciScintilla *editor = qobject_cast<QsciScintilla*>(now))
        {
            // an editor that takes the keyboard without its cursor moving says nothing by itself
            int line = 0, column = 0;
            editor->getCursorPosition(&line, &column);
            setCoordinates(line + 1, column + 1);
            return;
        }
        RowLabel->clear();
        ColumnLabel->clear();
    });
    // another tool comes to the front and the keyboard stays where it was, in an editor now out of sight
    connect(&toWorkSpaceSingle::Instance(), &toWorkSpace::activeToolChaged, this, [this](toToolWidget *)
    {
        QTimer::singleShot(0, this, [this]()
        {
            QWidget *has = QApplication::focusWidget();
            if (RowLabel && ColumnLabel && !(has && has->isVisible() && has->inherits("QsciScintilla")))
            {
                RowLabel->clear();
                ColumnLabel->clear();
            }
        });
    });
    // A connection that was made outside the connection dialog (a saved one
    // opened from the Connections panel) becomes one of the open ones
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_addConnection, this, [this](toConnection *made, bool tool)
    {
        try
        {
            // refuses one that is open already, and ends it
            Connections.addConnection(made);
            if (tool)
                createDefault();
        }
        TOCATCH
    });
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_createDefaultTool,
            this, &toMain::createDefault);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_setNeedCommit,
            this, &toMain::setNeedCommit);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_checkCaching,
            this, &toMain::checkCaching);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_showMessage,
            this, &toMain::showMessageImpl, Qt::QueuedConnection);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_editOpenFile,
            this, &toMain::editOpenFile);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_openPreferences,
            this, &toMain::openPreferences);
    connect(&toWorkSpaceSingle::Instance(), &toWorkSpace::activeToolChaged,
            this, &toMain::slotActiveToolChaged);


    show();

    createDockbars();           // keep after restoreState() and show(); the bars themselves come with createDocklets()
    applyFrame();

    if (savedState.isEmpty())
        // (when the window has its size and its layout: a panel's width is a part of the window's)
        QTimer::singleShot(0, this, &toMain::showStartPanels);

    statusBar()->addPermanentWidget(BackgroundLabel, 0);
    BackgroundLabel->show();
    BackgroundLabel->setToolTip(tr("No background queries."));

    // List of all connection provider finders
    std::vector<std::string> finders = ConnectionProviderFinderFactory::Instance().keys();
    // Resulting list of all the providers found
    toProvidersList &allProviders = toProvidersListSing::Instance(); // already populated in main.cpp see splash
    Q_UNUSED(allProviders);

#ifdef QT_DEBUG
    reportTimer = new QTimer(this);
    reportTimer->setInterval(5000);
    connect(reportTimer, &QTimer::timeout, this, &toMain::reportFocus);
    reportTimer->start();
#endif

    // (not when TOra is started only to have its actions checked: nobody is there to answer)
    if (Connections.isEmpty() && !QCoreApplication::arguments().contains("--check-actions")
            && !QCoreApplication::arguments().contains("--smoke-test"))
    {
        addConnection();
    }
}

void toMain::createActions()
{
    // ---------------------------------------- file menu - has it's own singleton class

    // ---------------------------------------- edit menu - has it's own singleton class

    // ---------------------------------------- help menu

    helpCurrentAct = new QAction(tr("C&urrent Context..."), this);
    helpCurrentAct->setShortcut(QKeySequence::HelpContents);

    helpContentsAct = new QAction(tr("&Contents..."), this);

    reportBugAct = new QAction(tr("&Report a Bug..."), this);
    reportBugAct->setObjectName("helpReportBug");
    reportBugAct->setToolTip(tr("Open the bug form of TOra on GitHub in your browser, with the versions of TOra, the operating system, Qt "
                                "and the Oracle client filled in. TOra itself sends nothing."));

    checkUpdatesAct = new QAction(tr("Check for &Updates..."), this);
    checkUpdatesAct->setObjectName("helpCheckUpdates");
    checkUpdatesAct->setToolTip(tr("Ask GitHub whether there is a newer version of TOra, and show what it says with the downloads "
                                   "for this system. TOra downloads and installs nothing."));

    aboutAct = new QAction(tr("&About TOra..."), this);

    aboutQtAct = new QAction(tr("About &Qt..."), this);

    // ---------------------------------------- windows menu
    windowCloseAct = new QAction(tr("C&lose"), this);
    windowCloseAllAct = new QAction(tr("Close &All"), this);

    // A newer version found by the check at start is told in the status bar,
    // with a link to the Version tab of About; nothing else happens
    connect(&toUpdaterSingle::Instance(), &toUpdater::newerVersion, this, [this](const QString &tag)
    {
        const QString version = tag.startsWith('v') ? tag.mid(1) : tag;   // "v4.0.0-alpha.8" as "4.0.0-alpha.8"
        if (QLabel *shown = findChild<QLabel*>("newerVersion"))
        {
            shown->setText(tr("<a href=\"#\">TOra %1 is out</a>").arg(version.toHtmlEscaped()));
            return;
        }
        QLabel *newer = new QLabel(tr("<a href=\"#\">TOra %1 is out</a>").arg(version.toHtmlEscaped()), this);
        newer->setObjectName("newerVersion");
        newer->setToolTip(tr("Show what is new and where to download it"));
        connect(newer, &QLabel::linkActivated, this, [this]()
        {
            toAbout about(this, "About TOra", true, toAbout::VersionTab);
            about.exec();
        });
        statusBar()->addPermanentWidget(newer, 0);
    });
    toUpdaterSingle::Instance().check(/*force=>*/false);
}


void toMain::createMenus()
{
    menuBar()->addMenu(&fileMenu);
    connect(fileMenu.newConnAct, &QAction::triggered, this, &toMain::addConnection);
    connect(fileMenu.closeConnAct, &QAction::triggered, this, &toMain::delCurrentConnection);
    connect(fileMenu.localIndexAct, &QAction::triggered, this, &toMain::showLocalIndex);
    connect(fileMenu.importConnAct, &QAction::triggered, this, [this]() { toNewConnection::importSaved(this); });
    connect(fileMenu.exportConnAct, &QAction::triggered, this, [this]() { toNewConnection::exportSaved(this); });

    connect(&fileMenu,
            &QMenu::triggered,
            this,
            &toMain::commandCallback);

    connect(fileMenu.recentMenu,
            &QMenu::triggered,
            this,
            &toMain::recentCallback);

    menuBar()->addMenu(&editMenu);

    // The order of the menu bar is Toad's: File, Edit, the menu of the tool
    // in front (see addCustomMenu), Session, Database, View, Utilities,
    // Window, Help.
    connectionsMenu = menuBar()->addMenu(tr("&Session"));
    connect(connectionsMenu, &QMenu::aboutToShow, this, &toMain::updateConnectionsMenu);

    databaseMenu = menuBar()->addMenu(tr("&Database"));
    connect(databaseMenu,
            &QMenu::triggered,
            this,
            &toMain::commandCallback);

    // Use only when there are any docklets registered
    if (toDocklet::docklets().count())
    {
        viewMenu = menuBar()->addMenu(tr("&View"));
        for (const auto dockletsCopy = toDocklet::docklets(); toDocklet *let : dockletsCopy)
        {
            viewMenu->addAction(new QAction(let->icon(),
                                            let->name(),
                                            0));
        }

        connect(viewMenu,
                &QMenu::triggered,
                this,
                &toMain::viewCallback);
        // An entry shows or hides its panel: the check mark says which it is now.
        connect(viewMenu, &QMenu::aboutToShow, this, [this]()
        {
            // After the panels, what the tool in front offers (the SQL
            // Editor's results pane); the entries of the last tool go first
            for (QAction *action : viewMenu->actions())
                if (action->property("toolView").toBool())
                {
                    viewMenu->removeAction(action);
                    if (action->isSeparator())
                        delete action;
                }
            if (toToolWidget *tool = Workspace.currentTool())
            {
                const QList<QAction*> own = tool->viewActions();
                if (!own.isEmpty())
                {
                    viewMenu->addSeparator()->setProperty("toolView", true);
                    for (QAction *action : own)
                    {
                        action->setProperty("toolView", true);
                        viewMenu->addAction(action);
                    }
                }
            }
            for (QAction *action : viewMenu->actions())
            {
                toDocklet *let = toDocklet::docklet(action->text());
                if (!let)
                    continue;
                action->setCheckable(true);
                action->setChecked(dockletShown(let));
            }
        });

        // Toolbars and panels back where a layout has them
        viewMenu->addSeparator();
        QMenu *reset = viewMenu->addMenu(tr("&Reset Layout"));
        resetCompactAct = reset->addAction(tr("&Compact"));
        resetCompactAct->setObjectName("viewResetCompact");
        resetCompactAct->setToolTip(tr("The tools used most and a \"Tools\" button in the first row of toolbars; "
                                       "the connections at the left, the assistant at the right"));
        resetClassicAct = reset->addAction(tr("C&lassic (Toad-like)"));
        resetClassicAct->setObjectName("viewResetClassic");
        resetClassicAct->setToolTip(tr("A button for every tool in a second row of toolbars; the left column, and no other panel but an open Assistant"));
        reset->setToolTipsVisible(true);
    }

    utilitiesMenu = menuBar()->addMenu(tr("&Utilities"));
    connect(utilitiesMenu,
            &QMenu::triggered,
            this,
            &toMain::commandCallback);
    ToolsRegistrySing::Instance().toolsMenu(databaseMenu, utilitiesMenu);

    // windows menu handled separately by update function
    windowsMenu = menuBar()->addMenu(tr("&Window"));
    connect(windowsMenu, &QMenu::aboutToShow, this, &toMain::updateWindowsMenu);

    // Refresh QAction shortcuts when tools are added/removed
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_toolWidgetAdded,
            this, &toMain::updateWindowsMenu);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_toolWidgetRemoved,
            this, &toMain::updateWindowsMenu);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_toolWidgetsReordered,
            this, &toMain::updateWindowsMenu);

    connect(windowsMenu,
            &QMenu::triggered,
            this,
            &toMain::windowCallback);

    helpMenu = menuBar()->addMenu(tr("&Help"));

    helpMenu->addAction(helpCurrentAct);
    helpMenu->addAction(helpContentsAct);
	helpMenu->addSeparator();
    helpMenu->addAction(reportBugAct);
    helpMenu->addAction(checkUpdatesAct);
    helpMenu->setToolTipsVisible(true);
	helpMenu->addSeparator();
    helpMenu->addAction(aboutAct);
    helpMenu->addAction(aboutQtAct);

    connect(helpMenu,
            &QMenu::triggered,
            this,
            &toMain::commandCallback);
}


void toMain::addCustomMenu(QMenu *menu)
{
    this->menuBar()->insertMenu(connectionsMenu->menuAction(), menu);
}

void toMain::createToolbars()
{
    editToolbar = Utils::toAllocBar(this, tr("Application"));
    editToolbar->setObjectName("editToolbar");

    editToolbar->addAction(fileMenu.openAct);
    editToolbar->addAction(fileMenu.saveAct);
    editToolbar->addAction(fileMenu.saveAsAct);
    editToolbar->addSeparator();

    editToolbar->addAction(editMenu.undoAct);
    editToolbar->addAction(editMenu.redoAct);
    editToolbar->addAction(editMenu.cutAct);
    editToolbar->addAction(editMenu.copyAct);
    editToolbar->addAction(editMenu.pasteAct);
    editToolbar->addSeparator();

    editToolbar->addAction(editMenu.searchReplaceAct);

    connectionToolbar = Utils::toAllocBar(this, tr("Connections"));
    connectionToolbar->setObjectName("connectionToolbar");

    connectionToolbar->addAction(fileMenu.newConnAct);
    connectionToolbar->addAction(fileMenu.closeConnAct);
    connectionToolbar->addAction(fileMenu.commitAct);
    connectionToolbar->addAction(fileMenu.rollbackAct);
    // These two end a transaction: spell them out
    for (QAction *action : { fileMenu.commitAct, fileMenu.rollbackAct })
        if (QToolButton *button = qobject_cast<QToolButton*>(connectionToolbar->widgetForAction(action)))
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connectionToolbar->addSeparator();

    connectionToolbar->addAction(fileMenu.stopAct);
    connectionToolbar->addSeparator();

    ConnectionSelection = new QComboBox(connectionToolbar);
    ConnectionSelection->setMinimumWidth(toLook::compactTools() ? 240 : 300);   // (the tools share the row)
    ConnectionSelection->setFocusPolicy(Qt::NoFocus);
    ConnectionSelection->setToolTip(tr("Connection used by new tools"));
    connectionToolbar->addWidget(ConnectionSelection);
    ConnectionSelection->setModel(&toConnectionRegistrySing::Instance());
    connect(ConnectionSelection, &QComboBox::currentIndexChanged, &toConnectionRegistrySing::Instance(), &toConnectionRegistry::slotViewIndexChanged);
    connect(&toConnectionRegistrySing::Instance(), qOverload<int>(&toConnectionRegistry::activeConnectionChanged), ConnectionSelection, &QComboBox::setCurrentIndex);

    // Reflect and change only the active tab's schema. Other worksheets must
    // keep their own name resolution.
    // The label and the box are one item of the toolbar: when the row is
    // short they go into the overflow together, never the label alone
    QWidget *schemaPair = new QWidget(connectionToolbar);
    schemaPair->setObjectName("mainSchemaPair");
    QHBoxLayout *pairLayout = new QHBoxLayout(schemaPair);
    pairLayout->setContentsMargins(0, 0, 0, 0);
    pairLayout->setSpacing(4);
    QLabel *schemaLabel = new QLabel(tr("Schema"), schemaPair);
    SchemaSelection = new toMainSchemaBox(schemaPair);
    SchemaSelection->setObjectName("mainSchemaBox");
    SchemaSelection->setMinimumWidth(160);
    SchemaSelection->setFocusPolicy(Qt::NoFocus);
    SchemaSelection->setToolTip(tr("Schema of the tab in front; changing it changes that tab's alone"));
    // a tab with no schema chosen shows none
    SchemaSelection->setPlaceholderText(tr("(no schema)"));
    schemaLabel->setBuddy(SchemaSelection);
    pairLayout->addSpacing(4);
    pairLayout->addWidget(schemaLabel);
    pairLayout->addWidget(SchemaSelection);
    connectionToolbar->addWidget(schemaPair);
    connect(SchemaSelection, &QComboBox::textActivated, this, [this](const QString &text)
    {
        if (!m_boundSchema)
            return;
        const int at = m_boundSchema->findText(text);
        if (at < 0)
            return;
        // as a choice of the user in the tab's own: tools listen to either signal
        m_boundSchema->setCurrentIndex(at);
        emit m_boundSchema->activated(at);
        emit m_boundSchema->textActivated(text);
    });
    bindSchema(nullptr);
    connect(&toConnectionRegistrySing::Instance(), qOverload<QModelIndex>(&toConnectionRegistry::activeConnectionChanged), this, &toMain::connectionSelectionChanged);

    // Flow: the connection and its schema lead the row, so that when it is
    // short the editing icons go into the overflow first (a row gives its
    // later toolbars the space that is left). A saved layout still wins.
    if (toLook::theme() == toLook::Theme::Flow)
        insertToolBar(editToolbar, connectionToolbar);

    // Use the compact toolbar for new profiles. Preserve existing layouts until
    // View > Reset Layout.
    const bool compact = compactTools();
    if (!compact)
        addToolBarBreak();

    toolsToolbar = Utils::toAllocBar(this, tr("Tools"));
    toolsToolbar->setObjectName("toolsToolbar");
    ToolsRegistrySing::Instance().toolsToolbar(toolsToolbar, compact);
}

bool toMain::compactTools()
{
    return toLook::compactTools();
}

bool toMain::startsShown(const toDocklet *let)
{
    // what a new profile and the compact layout show beside the work area
    return let->inherits("toViewConnections") || let->inherits("toAssistantDock");
}

void toMain::showStartPanels()
{
    QList<QDockWidget*> sized;
    QList<int> widths;
    for (const auto docklets = toDocklet::docklets(); toDocklet *let : docklets)
        if (startsShown(let))
        {
            setDockletShown(let, true);
            if (let->defaultWidth() > 0)
            {
                sized << let;
                widths << let->defaultWidth();
            }
        }
    // their widths once all of them are in: a panel shown after another
    // takes its room from the ones before
    if (!sized.isEmpty())
        resizeDocks(sized, widths, Qt::Horizontal);
}

void toMain::applyFrame()
{
    if (!Shell)
    {
        toFlowShell::Parts parts;
        parts.window = this;
        parts.classicBars = { editToolbar, connectionToolbar, toolsToolbar };
        parts.sideBars = { leftDockbar, rightDockbar };
        parts.connection = ConnectionSelection;
        parts.schema = SchemaSelection;
        parts.commit = fileMenu.commitAct;
        parts.rollback = fileMenu.rollbackAct;
        parts.newConnection = fileMenu.newConnAct;
        parts.open = fileMenu.openAct;
        parts.save = fileMenu.saveAct;
        parts.search = editMenu.searchReplaceAct;
        parts.memory = MemoryLabel;
        parts.showDocklet = [this](toDocklet *let, bool shown) { setDockletShown(let, shown); };
        Shell = new toFlowShell(parts, this);
        // the column's two entries above the layouts
        if (viewMenu && resetCompactAct)
            if (QMenu *reset = qobject_cast<QMenu*>(resetCompactAct->parent()))
            {
                const QList<QAction*> all = viewMenu->actions();
                const int at = all.indexOf(reset->menuAction());
                QAction *before = at > 0 && all.at(at - 1)->isSeparator() ? all.at(at - 1) : reset->menuAction();
                viewMenu->insertSeparator(before);
                viewMenu->insertActions(before, { Shell->columnAction(), Shell->separateAction() });
            }
    }
    Shell->apply();
}

void toMain::lookChanged()
{
    applyFrame();
    // what took its colors when it was made takes them again
    // a lexer holds a color and a ground for each kind of word from when it was made
    for (toSqlText *editor : findChildren<toSqlText*>())
        editor->setHighlighter(editor->highlighter());
    // and a plain text pane (Output) the palette it was made with
    for (QWidget *widget : QApplication::allWidgets())
        if (toScintilla *plain = qobject_cast<toScintilla*>(widget); plain && !qobject_cast<toSqlText*>(widget))
            plain->takePalette();
    for (QWidget *widget : QApplication::allWidgets())
        if (widget->inherits("toAssistantChat") || widget->inherits("toAssistantChatView"))
        {
            QEvent changed(QEvent::PaletteChange);
            QCoreApplication::sendEvent(widget, &changed);
            for (QWidget *inner : widget->findChildren<QWidget*>())
            {
                QEvent again(QEvent::PaletteChange);
                QCoreApplication::sendEvent(inner, &again);
            }
        }
    if (!editToolbar || !connectionToolbar || toolBarArea(editToolbar) != Qt::TopToolBarArea
            || toolBarArea(connectionToolbar) != Qt::TopToolBarArea || toolBarBreak(connectionToolbar)
            || editToolbar->isHidden() || connectionToolbar->isHidden())
        return;
    const QRect edit = editToolbar->geometry(), connection = connectionToolbar->geometry();
    if (edit.top() != connection.top())
        return; // not one row: the user's
    const bool flow = toLook::theme() == toLook::Theme::Flow;
    if (flow && edit.right() < connection.left())
        insertToolBar(editToolbar, connectionToolbar);
    else if (!flow && connection.right() < edit.left())
        insertToolBar(connectionToolbar, editToolbar);
}

void toMain::resetLayout(bool compact)
{
    toLook::setCompactTools(compact);

    // the toolbars: back to the top, in their order, the tools in the first
    // row when they are few
    toolsToolbar->clear();
    ToolsRegistrySing::Instance().toolsToolbar(toolsToolbar, compact);
    removeToolBarBreak(toolsToolbar);
    const bool flow = toLook::theme() == toLook::Theme::Flow;   // the connection first, as when made
    for (QToolBar *bar : { flow ? connectionToolbar : editToolbar, flow ? editToolbar : connectionToolbar, toolsToolbar })
    {
        if (bar == toolsToolbar && !compact)
            addToolBarBreak(Qt::TopToolBarArea);
        addToolBar(Qt::TopToolBarArea, bar);
        bar->setVisible(!flow);   // Flow has its own command row; these wait, placed, for another look
    }

    // the panels: docked at their own side, shown or not
    // (the Assistant stays when it is open: a conversation may be under way, and it may have asked for this)
    toDocklet *assistant = nullptr;
    for (const auto docklets = toDocklet::docklets(); toDocklet *let : docklets)
    {
        if (let->objectName() == QLatin1String("Assistant Docklet") && dockletShown(let))
        {
            // not closed, but back at its own side like the others
            assistant = let;
            let->setFloating(false);
            addDockWidget(let->defaultArea(), let);
            let->show();
            continue;
        }
        setDockletShown(let, false);
        let->setFloating(false);
        let->setProperty("placedOnce", false);
    }
    if (compact)
        showStartPanels();
    else if (assistant)
        setDockletShown(assistant, true);
    if (Shell)
        Shell->resetColumn(true);       // the left column is part of both layouts
    // (closing the QueryModel panel above counted as the user's: in the
    // compact layout it opens by itself, in the classic one by hand)
    toLook::setQueryModelOpens(compact);
    Utils::toStatusMessage(compact ? tr("Layout: compact") : tr("Layout: classic"), false, false);
}

void toMain::createStatusbar()
{
    statusBar()->showMessage(QString());

    MemoryLabel = new QLabel(statusBar());
    statusBar()->addPermanentWidget(MemoryLabel);
    MemoryLabel->setMinimumWidth(60);

    QTimer *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &toMain::updateMemory);
    timer->start(1000);


    PendingLabel = new QLabel(tr("Uncommitted changes"), statusBar());
    PendingLabel->setToolTip(tr("The session of the current tool has a transaction open. Commit or roll back to end it."));
    PendingLabel->setStyleSheet("QLabel { background-color: #f67400; color: white; font-weight: bold; border-radius: 3px; padding: 1px 8px; }");
    PendingLabel->hide();
    statusBar()->addPermanentWidget(PendingLabel);

    IndexProgress = new QProgressBar(statusBar());
    IndexProgress->setMaximumWidth(160);
    IndexProgress->setTextVisible(false);
    IndexProgress->hide();
    statusBar()->addPermanentWidget(IndexProgress);
    connect(&toConnectionRegistrySing::Instance(), &QAbstractItemModel::rowsInserted, this, &toMain::connectionsAdded);

    toEditorTypeButtonSingle::Instance().setDisabled(true);
#ifdef TORA_EXPERIMENTAL
    // (without the experimental editors there is one kind, and nothing to choose)
    statusBar()->addPermanentWidget(&toEditorTypeButtonSingle::Instance());
#endif

    toHighlighterTypeButtonSingle::Instance().setDisabled(true);
    statusBar()->addPermanentWidget(&toHighlighterTypeButtonSingle::Instance());

    RowLabel = new QLabel(statusBar());
    statusBar()->addPermanentWidget(RowLabel);
    RowLabel->setMinimumWidth(60);
    RowLabel->setToolTip(tr("The line of the text the cursor is on"));

    ColumnLabel = new QLabel(statusBar());
    statusBar()->addPermanentWidget(ColumnLabel);
    ColumnLabel->setMinimumWidth(60);
    ColumnLabel->setToolTip(tr("The cursor's place in its line"));

    QToolButton *dispStatus = new toPopupButton(statusBar(), "dispStatus");
    dispStatus->setIcon(toIcons::icon("up"));
    dispStatus->setToolTip(tr("Earlier status messages"));
    statusBar()->addPermanentWidget(dispStatus, 0);
    statusMenu = new QMenu(dispStatus);
    dispStatus->setMenu(statusMenu);
    dispStatus->setPopupMode(QToolButton::MenuButtonPopup);
    connect(statusMenu,
            &QMenu::aboutToShow,
            this,
            &toMain::updateStatusMenu);
    connect(statusMenu,
            &QMenu::triggered,
            this,
            &toMain::statusCallback);
    connect(dispStatus,
            &QAbstractButton::pressed,
            dispStatus,
            &QToolButton::showMenu);
}


void toMain::createDocklets()
{
    for (const auto docklets = toDocklet::docklets(); toDocklet *let : docklets)
        addDockWidget(let->defaultArea(), let);

    // Register sidebars before restoreState(). On Windows, Qt can defer a
    // maximized layout until resize and omit bars added in the meantime.
    leftDockbar = new toDockbar(Qt::LeftToolBarArea,
                                tr("Left Dockbar"),
                                this);
    addToolBar(Qt::LeftToolBarArea, leftDockbar);
    leftDockbar->hide();

    rightDockbar = new toDockbar(Qt::RightToolBarArea,
                                 tr("Right Dockbar"),
                                 this);
    addToolBar(Qt::RightToolBarArea, rightDockbar);
    rightDockbar->hide();
}


// must call this after restoreState()

void toMain::createDockbars()
{
    // toDockbar keeps it's own settings, but just in case something
    // goes wrong, or a new setup, add any visible docklets to the
    // dockbar.

    for (const auto dockletsCopy = toDocklet::docklets(); toDocklet *let : dockletsCopy)
    {
        // A place kept from before the panel's sides were narrowed: where it
        // belongs now. Only a panel that has a place: one that was never
        // shown has none, and is not to be put into the window here.
        const Qt::DockWidgetArea at = dockWidgetArea(let);
        if (at != Qt::NoDockWidgetArea && !(let->allowedAreas() & at))
        {
            const bool shown = let->isVisible();
            let->setFloating(false);
            addDockWidget(let->defaultArea(), let);
            let->setVisible(shown);
        }
        if (!let->opensAtStart() && dockWidgetArea(let) != Qt::NoDockWidgetArea)
            let->close();
        if (let->isVisible())
            moveDocklet(let, dockWidgetArea(let));

        connect(let,
                &toDocklet::dockletLocationChanged,
                this,
                &toMain::moveDocklet);
    }

    leftDockbar->restoreState(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LeftDockbarState).toByteArray());
    rightDockbar->restoreState(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::RightDockbarState).toByteArray());

    // a tab kept for a panel that has none any more
    for (const auto all = toDocklet::docklets(); toDocklet *let : all)
        if (!let->hasSideTab())
        {
            leftDockbar->removeDocklet(let);
            rightDockbar->removeDocklet(let);
        }

    // a bar the saved layout showed, with no side tab in it now: not an empty strip
    for (toDockbar *bar : { leftDockbar, rightDockbar })
        if (bar->actions().isEmpty())
            bar->hide();
}

void toMain::updateWindowsMenu(void)
{
    // i'm lazy and this beats the hell out of tracking all the
    // windowsMenu actions and adding/removing each.
    windowsMenu->clear();
    QList<toToolWidget*> tools = toWorkSpaceSingle::Instance().toolWindowList();
    windowCloseAct->setDisabled(tools.empty());
    windowCloseAllAct->setDisabled(tools.empty());

    windowsMenu->addAction(windowCloseAct);
    windowsMenu->addAction(windowCloseAllAct);
    windowsMenu->addSeparator();

    toToolWidget *currentTool = toWorkSpaceSingle::Instance().currentTool();
    int index = 0;
    for (toToolWidget *tool : std::as_const(tools))
    {
        QAction *action = tool->activationAction();
        windowsMenu->addAction(action);
        action->setChecked(tool == currentTool);
        if (index < 9)
        {
            action->setText( QString("&") + QString::number(index + 1) + QString(" ") + tool->windowTitle());
            //caption = "&" + QString::number(index + 1) + "  " + caption;
            action->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key(Qt::Key_1 + index++)));
        }
    }
}

// Rebuild the Session menu on open to reflect current connections, database
// sessions and running statements.
void toMain::updateConnectionsMenu(void)
{
    connectionsMenu->clear();
    fileMenu.nameClose();
    connectionsMenu->addAction(fileMenu.newConnAct);
    connectionsMenu->addAction(fileMenu.closeConnAct);
    QAction *endAll = connectionsMenu->addAction(tr("End &All Connections"));
    endAll->setObjectName("session.end_all_connections");
    endAll->setEnabled(!Connections.isEmpty());
    connect(endAll, &QAction::triggered, this, [this]()
    {
        // each asks about what it has open; a no ends it there
        while (!Connections.isEmpty())
            if (!delCurrentConnection())
                break;
    });
    connectionsMenu->addSeparator();
    connectionsMenu->addAction(fileMenu.commitAct);
    connectionsMenu->addAction(fileMenu.rollbackAct);
    if (auto *sheet = qobject_cast<toWorksheet *>(Workspace.currentTool()))
        if (auto *action = sheet->traceAction(); action && action->isVisible())
            connectionsMenu->addAction(action);
    connectionsMenu->addSeparator();

    QMenu *switchTo = connectionsMenu->addMenu(tr("&Go to connection"));
    QMenu *disconnectOne = connectionsMenu->addMenu(tr("&Disconnect"));
    switchTo->setEnabled(Connections.connections().size() > 1);
    disconnectOne->setEnabled(!Connections.isEmpty());
    toConnection *current = Connections.isEmpty() ? nullptr : &Connections.currentConnection();
    for (toConnection *each : Connections.connections())
    {
        const QPointer<toConnection> guarded(each);
        QAction *go = switchTo->addAction(each->label());
        go->setCheckable(true);
        go->setChecked(each == current);
        connect(go, &QAction::triggered, this, [this, guarded]()
        {
            if (guarded)
                Connections.changeConnection(*guarded);
        });
        QAction *end = disconnectOne->addAction(each->label());
        connect(end, &QAction::triggered, this, [this, guarded]()
        {
            if (!guarded)
                return;
            Connections.changeConnection(*guarded);
            delCurrentConnection();
        });
    }

    if (current)
    {
        connectionsMenu->addSeparator();
        QMenu *pool = connectionsMenu->addMenu(tr("Database sessions of this &connection"));
        pool->setToolTip(tr("The sessions TOra has open in the database for the current connection, and the statement each is running"));
        try
        {
            current->connectionsMenu(pool);
        }
        catch (...)
        {
        }
    }
}


void toMain::windowCallback(QAction *action)
{
    // action's parent is the window widget. get parent and raise it.
    if (action == NULL || qobject_cast<QWidget*>(action->parent()) == NULL)
        return;

    if (action == windowCloseAllAct)
    {
        toWorkSpaceSingle::Instance().closeAllToolWidgets();
    }
    else if (action == windowCloseAct)
    {
        toToolWidget *currentTool = toWorkSpaceSingle::Instance().currentTool();
        toWorkSpaceSingle::Instance().closeToolWidget(currentTool);
    }
    else
    {
        toToolWidget *requestedTool = dynamic_cast<toToolWidget*>(action->parent());
        Q_ASSERT_X(requestedTool, qPrintable(__QHERE__), "QAction - invalid parent");
        toWorkSpaceSingle::Instance().setCurrentTool(requestedTool);
    }
}


void toMain::recentCallback(QAction *action)
{
    if (!action)
        return;

    toEditWidget *edit = NULL;
    QWidget *currWidget = qApp->focusWidget();
    while (currWidget && !edit)
    {
        edit = dynamic_cast<toEditWidget *>(currWidget);
        currWidget = currWidget->parentWidget();
    }

    if (edit)
        edit->editOpen(action->toolTip());
    else
        this->editOpenFile(action->toolTip());
}

void toMain::statusCallback(QAction *action)
{
    new toMemoEditor(this, action->toolTip());
}

void toMain::viewCallback(QAction *action)
{
    if (action == resetCompactAct || action == resetClassicAct)
    {
        resetLayout(action == resetCompactAct);
        return;
    }
    toDocklet *let = toDocklet::docklet(action->text());
    if (!let)
        return;
    setDockletShown(let, !dockletShown(let));
}

bool toMain::dockletShown(toDocklet *let) const
{
    return let->isVisible() || (leftDockbar && leftDockbar->contains(let)) || (rightDockbar && rightDockbar->contains(let));
}

void toMain::setDockletShown(toDocklet *let, bool shown)
{
    // closed, with its tab still at the side: on screen again
    if (shown && !let->isVisible() && dockletShown(let))
    {
        let->show();
        return;
    }
    if (shown == dockletShown(let))
        return;
    if (!shown)
    {
        let->close();
        leftDockbar->removeDocklet(let);
        rightDockbar->removeDocklet(let);
        return;
    }

    addDockWidget(let->defaultArea(), let);
    const bool placedBefore = restoreDockWidget(let);
    // a place kept from before the panel's sides were narrowed: where it belongs now
    if (!(let->allowedAreas() & dockWidgetArea(let)))
    {
        let->setFloating(false);
        addDockWidget(let->defaultArea(), let);
    }
    // Without a saved position for this panel nothing above shows it
    let->show();
    // its width for the first time it shows; after that it has the one it
    // was left with, in this run as from one run to the next
    if (!placedBefore && !let->property("placedOnce").toBool() && let->defaultWidth() > 0)
        resizeDocks({ let }, { let->defaultWidth() }, Qt::Horizontal);
    let->setProperty("placedOnce", true);
    moveDocklet(let, dockWidgetArea(let));
}


void toMain::moveDocklet(toDocklet *let, Qt::DockWidgetArea area)
{
    if (!let->hasSideTab())
    {
        // none at either side
        leftDockbar->removeDocklet(let);
        rightDockbar->removeDocklet(let);
        return;
    }
    if (area == Qt::LeftDockWidgetArea)
    {
        rightDockbar->removeDocklet(let);
        leftDockbar->addDocklet(let);
    }

    if (area == Qt::RightDockWidgetArea)
    {
        leftDockbar->removeDocklet(let);
        rightDockbar->addDocklet(let);
    }

    if (area == Qt::BottomDockWidgetArea)
    {
        // the side bars hold only what is docked at their side
        leftDockbar->removeDocklet(let);
        rightDockbar->removeDocklet(let);
    }
}


void toMain::commandCallback(QAction *action)
{
    QWidget *focus = qApp->focusWidget();

    toEditWidget::FlagSetStruct editFlags;
    toEditWidget *edit = toEditWidget::findEdit(focus);

    if (action == fileMenu.openAct && !this->Connections.isEmpty())
    {
        if (edit && editFlags.Open)
            edit->editOpen();
        else
            this->editOpenFile(QString());
    }
    if (action == fileMenu.commitAct || action == fileMenu.rollbackAct)
        endTransactions(action == fileMenu.commitAct);
    else if (action == fileMenu.stopAct)
    {
        try
        {
            toConnection &conn = toConnectionRegistrySing::Instance().currentConnection();
            // a SQL Editor first, by its own Stop: it says "Cancelled." for
            // a statement that had given nothing yet
            for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool))
                    if (&sheet->connection() == &conn && sheet->stopEnabled())
                        sheet->stopStatement();
            conn.cancelAll();
            // Change the current override cursor back to a normal
            // cursor. This has no effect if there's no current
            // override, so this should not corrupt the cursor stack
            // in qApplication.
            qApp->changeOverrideCursor(Qt::ArrowCursor);
        }
        TOCATCH;
    }
    else if (action == fileMenu.refreshAct)
    {
        try
        {
            toConnectionRegistrySing::Instance().currentConnection().getCache().rereadCache();
        }
        TOCATCH;
        checkCaching();
    }
    else if (action == fileMenu.currentAct)
        ConnectionSelection->setFocus();
    else if (action == fileMenu.quitAct)
        close();
    else if (action == helpCurrentAct)
        toHelp::displayHelp();
    else if (action == helpContentsAct)
        toHelp::displayHelp(QString::fromLatin1("toc.html"));
    else if (action == reportBugAct)
    {
        // the client TOra loaded, if it loaded one
        const QString client = toBugReport::oracleClientVersion(toConnectionProviderRegistrySing::Instance().loaded("Oracle").value("LIBPATH").toString());
        const QUrl url = toBugReport::url(QString::fromLatin1(TORAVERSION), toBugReport::operatingSystem(),
                                          QString::fromLatin1(qVersion()), client);
        // only the browser is opened: what is filled in is there to be read before it is sent
        if (!QDesktopServices::openUrl(url))
            Utils::toStatusMessage(tr("No browser could be opened. The bug form is at %1").arg(url.toString(QUrl::RemoveQuery)));
    }
    else if (action == checkUpdatesAct)
    {
        toAbout about(this, "About TOra", true, toAbout::VersionTab);
        about.checkForUpdates();
        about.exec();
    }
    else if (action == aboutAct)
    {
        toAbout about(this, "About TOra", true);
        about.exec();
    }
    else if (action == aboutQtAct)
        QApplication::aboutQt();
}

void toMain::addConnection(void)
{
    try
    {
        toNewConnection newConnection(this);

        toConnection *conn = NULL;

        if (newConnection.exec())
            conn = newConnection.connection();

        if (conn)
        {
            Connections.addConnection(conn);
            // New connection was added - create a default tool for it
            createDefault();
        }
    }
    TOCATCH
}

// A connection is new: its local index is brought up to date, or offered,
// and what the indexer does is shown in the status bar.
void toMain::connectionsAdded()
{
    for (toConnection *connection : toConnectionRegistrySing::Instance().connections())
    {
        if (connection->findChild<toMetadataIndexer*>(QString(), Qt::FindDirectChildrenOnly))
            continue; // seen before
        toMetadataIndexer &indexer = toMetadataIndexer::of(*connection);
        const QPointer<toConnection> its(connection);
        // whether this connection is the one of the tab in front
        const auto inFront = [its]()
        {
            try
            {
                if (toToolWidget *tool = toWorkSpaceSingle::Instance().currentTool())
                    return its && &tool->connection() == its.data();
            }
            catch (...)
            {
            }
            return true;
        };
        // the index never takes the place of what a statement said: its bar goes on showing
        const auto lineFree = [this]()
        {
            const QString now = statusBar()->currentMessage();
            return now.isEmpty() || now == m_indexDoing || now == m_indexSaid;
        };
        connect(&indexer, &toMetadataIndexer::progress, this, [this, its, inFront, lineFree](int done, int total, const QString &what)
        {
            IndexProgress->setVisible(total > 0);
            IndexProgress->setRange(0, qMax(total, 1));
            IndexProgress->setValue(done);
            IndexProgress->setToolTip(what);
            // a small schema is read in a few seconds: the text is what is
            // noticed. Under another connection's tab it would read as that one's.
            if (total > 0 && inFront() && lineFree())
            {
                m_indexDoing = what;
                m_indexDoingOf = its;
                statusBar()->showMessage(what);
            }
        });
        connect(&indexer, &toMetadataIndexer::finished, this, [this, its, lineFree](const QString &result, bool)
        {
            const bool mayTell = lineFree();
            // what it was doing is over, whichever tab is in front by now;
            // another connection's build goes on saying its own
            if (m_indexDoingOf == its)
            {
                if (!m_indexDoing.isEmpty() && statusBar()->currentMessage() == m_indexDoing)
                    statusBar()->clearMessage();
                m_indexDoing.clear();
            }
            // said for the connection in front only: under another's tab it
            // would read as that one's. Stays until something else is said there
            toConnection *front = nullptr;
            try
            {
                if (toToolWidget *tool = toWorkSpaceSingle::Instance().currentTool())
                    front = &tool->connection();
            }
            catch (...)
            {
            }
            if ((front && its && front != its.data()) || !mayTell)
                return;
            m_indexSaid = result;
            m_indexSaidOf = its;
            statusBar()->showMessage(result);
        });
        indexer.start();
    }
}

void toMain::showLocalIndex()
{
    if (toConnectionRegistrySing::Instance().isEmpty())
        return;
    toMetadataIndexDialog dialog(toConnectionRegistrySing::Instance().currentConnection(), this);
    dialog.exec();
}

// Commit or Rollback of the main window: of the tool that holds the
// uncommitted work. It went to the tool in front, which need not be that
// one (a worksheet that had run nothing took TOra down); the work stayed.
// Work that is not in front is asked about first, that of one tab too.
void toMain::endTransactions(bool commit)
{
    // guarded: a Post may wait for the database, and a tab can be closed meanwhile
    QList<QPointer<toToolWidget>> holding;
    QPointer<toToolWidget> front = toWorkSpaceSingle::Instance().currentTool();
    // the tools that said they hold work (setNeedCommit), as the buttons show
    for (const QPointer<toToolWidget> &tool : std::as_const(m_pending))
    {
        if (!tool || (!qobject_cast<toWorksheet*>(tool) && !qobject_cast<toBrowser*>(tool)))
            continue;
        if (front && &tool->connection() != &front->connection())
            continue;
        holding << tool;
    }
    const QString verb = commit ? tr("commit") : tr("roll back");
    if (holding.isEmpty())
    {
        Utils::toStatusMessage(commit ? tr("Nothing to commit") : tr("Nothing to roll back"), false, false);
        setNeedCommit(front, false);
        return;
    }
    // the tool in front if it holds work, else those that do: they are named and asked about
    QStringList left;
    if (holding.contains(front))
    {
        for (const toToolWidget *tool : std::as_const(holding))
            if (tool != front)
                left << tool->windowTitle();
        holding = { front };
    }
    else
    {
        QStringList names;
        for (const toToolWidget *tool : std::as_const(holding))
        {
            names << tool->windowTitle();
            if (const toBrowser *browser = qobject_cast<const toBrowser*>(tool); browser && browser->hasTransaction())
                names.last() += tr(" (rows posted to %1)").arg(browser->postedTo().join(", "));
        }
        const QString text = holding.size() == 1 ? tr("The uncommitted work is not in the tab in front, but in:\n\n%1\n\n%2 it?")
                                                 : tr("These hold uncommitted work:\n\n%1\n\n%2 all of it?");
        if (toQuestion::ask(this, QMessageBox::Question, commit ? tr("Commit") : tr("Rollback"),
                            text.arg(names.join("\n"), commit ? tr("Commit") : tr("Roll back")),
                            QMessageBox::Yes | QMessageBox::No, QMessageBox::No, commit ? toQuestion::Plain : toQuestion::Destroys) != QMessageBox::Yes)
            return;
    }
    for (const QPointer<toToolWidget> &tool : std::as_const(holding))
    {
        if (!tool)
            continue;
        try
        {
            bool done = true;
            if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool))
                commit ? sheet->commitChanges() : sheet->rollbackChanges();
            else if (toBrowser *browser = qobject_cast<toBrowser*>(tool))
            {
                // a refused commit leaves nothing waiting either
                if (commit)
                    done = browser->commitChanges();
                else
                    browser->rollbackChanges();
            }
            // said only when it is done: a tab may put it off (rows still read) or be refused, and says so itself
            m_pending.removeAll(QPointer<toToolWidget>());
            if (done && tool && tool != front && !m_pending.contains(tool))
                Utils::toStatusMessage(tr("Did %1 in %2").arg(verb, tool->windowTitle()), false, false);
        }
        TOCATCH;
    }
    // The buttons stay lit for the others: say why. Nothing is said of the tab
    // in front: its own message tells how its commit or rollback went. That
    // may come a moment later (a worksheet ends its transaction on a thread),
    // so this waits until the tab in front holds nothing, and gives up quietly.
    if (left.isEmpty() || !front)
        return;
    QTimer *watch = new QTimer(this);
    watch->setInterval(300);
    connect(watch, &QTimer::timeout, this, [this, front, left, commit, watch, tries = 0]() mutable
    {
        m_pending.removeAll(QPointer<toToolWidget>());
        if (front && m_pending.contains(front) && ++tries < 20)
            return;
        watch->deleteLater();
        if (!front || m_pending.contains(front))
            return;
        QStringList still;
        for (const QPointer<toToolWidget> &tool : std::as_const(m_pending))
            if (tool && left.contains(tool->windowTitle()))
                still << tool->windowTitle();
        if (!still.isEmpty())
            Utils::toStatusMessage(tr("Still uncommitted in: %1. %2 again asks about it.").arg(still.join(", "), commit ? tr("Commit") : tr("Rollback")),
                                   false, false);
    });
    watch->start();
}

void toMain::setNeedCommit(toToolWidget *tool, bool needCommit)
{
    // each tool says whether it holds uncommitted work; the buttons are for
    // the connection: lit while any of its tools holds some, whichever is in
    // front (Commit and Rollback go to that tool, see endTransactions)
    m_pending.removeAll(QPointer<toToolWidget>());
    if (tool)
    {
        m_pending.removeAll(QPointer<toToolWidget>(tool));
        if (needCommit)
            m_pending << tool;
    }
    toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
    toToolWidget *about = front ? front : tool;
    if (about == NULL)
    {
        fileMenu.commitAct->setDisabled(true);
        fileMenu.rollbackAct->setDisabled(true);
        PendingLabel->hide();
        Utils::toHighlightAction(fileMenu.commitAct, false);
        return;
    }

    toConnection const& conn = about->connection();
    QStringList holding;
    for (const QPointer<toToolWidget> &each : std::as_const(m_pending))
        if (each && &each->connection() == &conn)
            holding << each->windowTitle();
    const bool pending = !holding.isEmpty();

    int pos = ConnectionSelection->currentIndex();
    QString dsc = conn.label(true);
    if (pending)
        dsc += QString::fromLatin1(" *");
    ConnectionSelection->setCurrentIndex(pos);
    ConnectionSelection->setItemText(pos, dsc);

    fileMenu.commitAct->setEnabled(pending);
    fileMenu.rollbackAct->setEnabled(pending);
    const QString where = pending ? tr("Uncommitted work in: %1").arg(holding.join(", ")) : QString();
    fileMenu.commitAct->setToolTip(pending ? tr("Commit transaction") + "\n" + where : tr("Commit transaction"));
    fileMenu.rollbackAct->setToolTip(pending ? tr("Rollback transaction") + "\n" + where : tr("Rollback transaction"));
    PendingLabel->setVisible(pending);
    PendingLabel->setToolTip(where);
    Utils::toHighlightAction(fileMenu.commitAct, pending);
}

bool toMain::delCurrentConnection(void)
{
    toConnection &conn = Connections.currentConnection();

    if (!conn.closeWidgets())
        return false;

    Connections.removeConnection(&conn);
    return true;
}

void toMain::closeEvent(QCloseEvent *event)
{
    if (m_exit == Drained)
    {
        event->accept();
        return;
    }
    if (m_exit == Draining)
    {
        event->ignore();
        return;
    }
    toWorkSpaceSingle::Instance().closeAllToolWidgets();
    if ( toWorkSpaceSingle::Instance().currentTool() != NULL) // at least one tool window refused to be closed
    {
        event->ignore();        // stop widget refused
        toLook::askRestart(false);
        return;
    }

    while (!Connections.isEmpty())
    {
        if (!delCurrentConnection())
        {
            event->ignore();
            toLook::askRestart(false);
            return;
        }
    }

    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::MainWindowGeometry, QVariant(saveGeometry()));
    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::MainWindowState, QVariant(saveState()));
    QSettings().setValue("Look/LayoutSavedUnder", toLook::theme() == toLook::Theme::Flow ? "flow" : "other");

    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::LeftDockbarState, QVariant(leftDockbar->saveState()));
    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::RightDockbarState, QVariant(rightDockbar->saveState()));

    toConfigurationNewSingle::Instance().saveAll();

    if (Connections.closedInUse().isEmpty())
    {
        event->accept();
        return;
    }
    // Not closed yet: the connections that are still in use are deleted by
    // calls on the main event loop, which a loop of our own here would hold up.
    event->ignore();
    m_exit = Draining;
    Connections.refuseNew();
    setEnabled(false);
    m_exitWaited.start();
    m_exitWatch = new QTimer(this);
    connect(m_exitWatch, &QTimer::timeout, this, &toMain::watchExit);
    m_exitWatch->start(100);
}

void toMain::watchExit()
{
    if (Connections.closedInUse().isEmpty())
    {
        m_exitWatch->stop();
        // gone before the window closes: Qt quits with the last window
        delete m_exitQuestion.data();
        m_exit = Drained;
        if (close())
            QCoreApplication::quit();
        return;
    }
    // asked again five seconds after Wait, Escape or the question's close button
    if (m_exitQuestion || m_exitWaited.elapsed() < 5000)
        return;
    // No parent and not modal: the window is disabled, and a modal question
    // would keep the connections from being deleted.
    m_exitQuestion = new QMessageBox(QMessageBox::Question, tr("TOra is waiting for the database"),
                                     tr("TOra is waiting for the database."), QMessageBox::NoButton, nullptr);
    m_exitQuestion->setObjectName("exitWaitQuestion");
    m_exitQuestion->setInformativeText(tr("Some operations have not finished. Quitting now may leave their outcome unknown."));
    QPushButton *waitFor = m_exitQuestion->addButton(tr("Wait"), QMessageBox::RejectRole);
    QPushButton *quitNow = m_exitQuestion->addButton(tr("Quit now"), QMessageBox::DestructiveRole);
    waitFor->setObjectName("exitWait");
    quitNow->setObjectName("exitQuitNow");
    m_exitQuestion->setDefaultButton(waitFor);
    m_exitQuestion->setEscapeButton(waitFor);
    m_exitQuestion->setModal(false);
    m_exitQuestion->setAttribute(Qt::WA_DeleteOnClose);
    connect(m_exitQuestion, &QDialog::finished, this, [this] { m_exitWaited.start(); });
    m_exitQuestion->setProperty("assistantGate", true);
    connect(quitNow, &QPushButton::clicked, this, []
    {
        // by the user's word only: statements that have not answered are
        // left to the server, and nothing of the program is torn down
        // under the threads that wait for them
        toConfigurationNewSingle::Instance().saveAll();
        fflush(nullptr);
        toLook::restartIfAsked();
        std::_Exit(0);
    });
    m_exitQuestion->show();
}

void toMain::createDefault(void)
{
    QString defName(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::DefaultTool).toString());
    toTool *DefaultTool = NULL;

    for (ToolsRegistrySing::ObjectType::iterator i = ToolsRegistrySing::Instance().begin();
            i != ToolsRegistrySing::Instance().end();
            ++i)
    {
        if (defName.isEmpty() || defName == i.key())
        {
            DefaultTool = i.value();
            break;
        }
    }

    if (DefaultTool)
        DefaultTool->createWindow();
}

void toMain::setCoordinates(int line, int col)
{
    QString str = tr("Row:") + " ";
    str += QString::number(line);
    RowLabel->setText(str);
    str = tr("Col:") + " ";
    str += QString::number(col);
    ColumnLabel->setText(str);
}

//void toMain::editSQL(const QString &str)
//{
//    if (!SQLEditor.isNull() && ToolsRegistrySing::Instance().contains(SQLEditor))
//    {
//        ToolsRegistrySing::Instance().value(SQLEditor)->createWindow();
//        emit sqlEditor(str);
//    }
//}

void toMain::updateStatusMenu(void)
{
    statusMenu->clear();
    for (const auto statusMessages = StatusMessages; QString const&message : statusMessages)
    {
        QAction *s = new QAction(statusMenu);
        if (message.length() > 75)
            s->setText(message.left(75) + "...");
        else
            s->setText(message);
        s->setToolTip(message.left(75));
        statusMenu->addAction(s);
    }
}

void toMain::connectionSelectionChanged(void)
{
    // Handle the situation when there are no connections open
    if (toConnectionRegistrySing::Instance().isEmpty())
    {
        for (ToolsRegistrySing::ObjectType::iterator i = ToolsRegistrySing::Instance().begin(); i != ToolsRegistrySing::Instance().end(); ++i)
        {
            (*i)->enableAction(false);
        }
        fileMenu.closeConnAct->setDisabled(true);
        fileMenu.nameClose();
        return;
    }

    fileMenu.closeConnAct->setEnabled(true);
    fileMenu.nameClose();

    toConnection const& conn = toConnectionRegistrySing::Instance().currentConnection();
    for (ToolsRegistrySing::ObjectType::iterator i = ToolsRegistrySing::Instance().begin(); i != ToolsRegistrySing::Instance().end(); ++i)
    {
        (*i)->enableAction(conn);
    }

    // The tab in front follows the connection (Go to connection, the
    // connection box): left behind, it would be another connection's under
    // this one's name, and Commit and Rollback would speak of the wrong one.
    // A tab brought to the front has changed the connection itself: nothing to do.
    toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
    bool others = false;
    try
    {
        others = front && &front->connection() != &conn;
    }
    catch (...)
    {
    }
    if (others)
    {
        QPointer<toToolWidget> pick = m_lastOf.value(&conn);
        if (!pick)
            for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
                try
                {
                    if (!pick && &each->connection() == &conn)
                        pick = each;
                }
                catch (...)
                {
                }
        const toConnection *wanted = &conn;
        if (pick)
            QTimer::singleShot(0, this, [pick, wanted]()
        {
            // still the connection in front, and still another's tab
            try
            {
                toToolWidget *now = toWorkSpaceSingle::Instance().currentTool();
                if (pick && !toConnectionRegistrySing::Instance().isEmpty()
                        && &toConnectionRegistrySing::Instance().currentConnection() == wanted
                        && (!now || &now->connection() != wanted))
                    toWorkSpaceSingle::Instance().setCurrentTool(pick);
            }
            catch (...)
            {
            }
        });
    }
}

void toMain::editOpenFile(const QString &file)
{
    toWorksheet *sheet = 0;
//    toEditWidget *Edit = toEditMenuSingle::Instance().editWidget();
//    if(Edit)
//        sheet = dynamic_cast<toWorksheet *>(Edit);

    if (!sheet)
    {
        toTool *pTool = ToolsRegistrySing::Instance().value("00010SQL Editor");
        if (pTool)
        {
            QWidget *win = pTool->createWindow();
            if (win)
                sheet = dynamic_cast<toWorksheet *>(win);
        }
        else
            printf("Couldn't find sql worksheet.\n");
    }

    if (!sheet)
        return;

    sheet->editor()->editOpen(file);
    sheet->setFocus();
}

void toMain::openPreferences()
{
    toPreferences::displayPreferences(this);
}

toDockbar* toMain::dockbar(toDocklet *let)
{
    if (rightDockbar->contains(let))
        return rightDockbar;
    return leftDockbar;
}

void toMain::showMessageImpl(QString str, bool save, bool log)
{
    using namespace ToConfiguration;
    // the status line, its history and the window of messages: no password
    str = toPasswordMask::mask(str);
    // A login that may not read a dictionary view is told so in one line: the
    // tools for administrators would else show the statement and its error in
    // a window for every page they open.
    const QString rights = toMissingRights::said(str);
    if (!rights.isEmpty())
    {
        statusBar()->showMessage(rights);
        statusBar()->setToolTip(str);
        if (log)
        {
            StatusMessages.append(rights);
            if (StatusMessages.size() > toConfigurationNewSingle::Instance().option(Global::HistorySizeInt).toInt())
                StatusMessages.takeFirst();
        }
        return;
    }
    if (!str.isEmpty())
    {
        int sec = toConfigurationNewSingle::Instance().option(Global::StatusMessageInt).toInt();
        if (save || sec == 0)
            statusBar()->showMessage(str.simplified());
        else
            statusBar()->showMessage(str.simplified(), sec * 1000);

        if (log)
        {
            StatusMessages.append(str);
            int HistorySize = toConfigurationNewSingle::Instance().option(Global::HistorySizeInt).toInt();
            if (StatusMessages.size() > HistorySize)
                StatusMessages.takeFirst();
            if (!toConfigurationNewSingle::Instance().option(Global::MessageStatusbarBool).toBool())
                displayMessage();
        }

        if (!save)
        {
            statusBar()->setToolTip(str);
        }
    }
}

void toMain::slotActiveToolChaged(toToolWidget *tool)
{
    // NOTE: a call to hasTransaction gets blocked until bg query finishes
    // TODO: implement non-blocking version of hasTransaction
    //setNeedCommit(tool, tool ? tool->hasTransaction() : false);
    lastToolWidget = tool;
    // Commit, Rollback and the note of waiting work are the connection's in
    // front: told again from what the tools have said, asking no session
    QTimer::singleShot(0, this, [this] { setNeedCommit(nullptr, false); });
    // the tab of each connection that was in front last: where Go to connection returns to
    try
    {
        if (tool)
            m_lastOf.insert(&tool->connection(), tool);
        // an index's result does not stay under a tab of another connection
        if (tool && !m_indexSaid.isEmpty() && statusBar()->currentMessage() == m_indexSaid && &tool->connection() != m_indexSaidOf.data())
        {
            m_indexSaid.clear();
            statusBar()->clearMessage();
        }
    }
    catch (...)
    {
    }
    bindSchema(tool);
}

// The main toolbar's schema box mirrors the schema drop-down of the tab in
// front: its entries and its choice, kept up as that one changes
void toMain::bindSchema(toToolWidget *tool)
{
    for (const QMetaObject::Connection &each : std::as_const(m_schemaFollow))
        disconnect(each);
    m_schemaFollow.clear();
    m_boundSchema = nullptr;
    if (tool)
        for (toResultSchema *each : tool->findChildren<toResultSchema*>())
            if (!m_boundSchema && !each->property("notTheToolsSchema").toBool())
                m_boundSchema = each;
    const auto copy = [this]()
    {
        const bool blocked = SchemaSelection->blockSignals(true);
        SchemaSelection->clear();
        if (m_boundSchema)
        {
            for (int i = 0; i < m_boundSchema->count(); ++i)
                SchemaSelection->addItem(m_boundSchema->itemText(i));
            SchemaSelection->setCurrentIndex(m_boundSchema->currentIndex());
        }
        else
        {
            // a tool without a schema of its own: the connection's, to read, not to choose
            QString schema;
            try
            {
                // asked of the registry: the tool in front may be on its way out
                schema = toConnectionRegistrySing::Instance().currentConnection().defaultSchema();
            }
            catch (...)
            {
            }
            SchemaSelection->addItem(schema.isEmpty() ? tr("(no schema)") : schema);
            SchemaSelection->setCurrentIndex(0);
        }
        SchemaSelection->setEnabled(m_boundSchema != nullptr);
        SchemaSelection->blockSignals(blocked);
    };
    copy();
    if (!m_boundSchema)
        return;
    // (the two lists hold the same entries in the same order)
    const auto follow = [this]()
    {
        if (!m_boundSchema)
            return;
        const int at = m_boundSchema->currentIndex();
        const bool blocked = SchemaSelection->blockSignals(true);
        SchemaSelection->setCurrentIndex(at < SchemaSelection->count() ? at : -1);
        SchemaSelection->blockSignals(blocked);
    };
    m_schemaFollow << connect(m_boundSchema, &QComboBox::currentIndexChanged, this, follow);
    // (said by the box itself when its list is whole)
    m_schemaFollow << connect(m_boundSchema, &QComboBox::currentTextChanged, this, follow);
    // the list is read from the database after the tool opens
    m_schemaFollow << connect(m_boundSchema->model(), &QAbstractItemModel::rowsInserted, this, copy);
    m_schemaFollow << connect(m_boundSchema->model(), &QAbstractItemModel::rowsRemoved, this, copy);
    m_schemaFollow << connect(m_boundSchema->model(), &QAbstractItemModel::modelReset, this, copy);
    m_schemaFollow << connect(m_boundSchema, &QObject::destroyed, this, [this]() { bindSchema(nullptr); });
}

void toMain::newVersionAvalable()
{

}

#include "core/tomemory.h"
void toMain::updateMemory()
{
    QString usage("Memory: %1 M ");
    MemoryLabel->setText(usage.arg(QString::number((qulonglong)getCurrentRSS())));
    if (Shell)
        Shell->refresh();   // (the schema of the tab in front and the auto commit choice have no signal of their own)
}

#ifdef QT_DEBUG
void toMain::reportFocus()
{
    QWidget *focus = qApp->focusWidget();
    TLOG(9, toDecorator, __HERE__) << (focus ? focus->metaObject()->className() : QString("NULL"))
                                   << '(' << (focus ? focus->objectName() : QString("NULL")) << ')'
                                   << std::endl;
}
#endif

void toMain::checkCaching(void)
{
    int num = 0;
    for (const auto connections = Connections.connections(); toConnection *conn : connections)
    {
        if (conn->getCache().cacheRefreshRunning())
            num++;
    }
    if (num == 0)
    {
        Poll.stop();
    }
    else
    {
        Poll.start(100);
    }
}


void toMain::displayMessage(void)
{
    if (StatusMessages.size() < 1)
        return;

    Message->appendText(*(--StatusMessages.end()));
}

/** Handle events from toEditWidget subclasses */
void toMain::receivedFocus(toEditWidget *widget)
{
    if (/*toWorksheetText *sheet = */dynamic_cast<toWorksheetText *>(widget))
    {
        RowLabel->setText("?");
        ColumnLabel->setText("?");
    }
}

/** Handle events from toEditWidget subclasses */
void toMain::lostFocus(toEditWidget *widget)
{
    RowLabel->setText(QString());
    ColumnLabel->setText(QString());
}

// The only instance, see core/tosingleton.h
template class toSingleton<QPlainTextEdit, toSingletonNoDestroy>;
