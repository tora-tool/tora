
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

#include "core/toeditortheme.h"
#include "core/topgstatement.h"
#include "core/toquestion.h"
#include "tools/toworksheet.h"
#include <QtWidgets/QHeaderView>
#include "widgets/tologpane.h"
#include "core/topasswordmask.h"
#include "core/toscriptoutput.h"
#include <QFontDatabase>
#include <QPlainTextEdit>
#include "parsing/toscriptsplit.h"
#include "parsing/tosqlwrites.h"
#include "core/tosessionstate.h"
#include "tools/tosubstitutionask.h"
#include "core/torowsmessage.h"
#include "core/toicons.h"
#include "core/tolook.h"
#include <QtCore/QScopedValueRollback>
#include <QtCore/QEvent>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QMenu>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolButton>
#include <QtCore/QRegularExpression>
#include "ui_toworksheetsetupui.h"

//#include "tools/tosgatrace.h"
//
#include "core/toeditablemenu.h"
#include "core/utils.h"
#include "core/toconfenum.h"
#include "core/tochangeconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectiontraits.h"
#include "tools/toparamget.h"
#include "debugger/todebugblock.h"
#include "debugger/todebugwindow.h"
#include "widgets/toworkspace.h"
#include <QMessageBox>
#include <QPushButton>
#include "tools/toresultbar.h"
#include "tools/toresultcols.h"
#include "tools/toresultflow.h"
#include "tools/toresultplan.h"
#include "tools/toplanflow.h"
#include "tools/toresultstats.h"
#include "tools/toresulttableview.h"
#include "tools/toworksheettrace.h"
#include "tools/toresultview.h"
#include "widgets/toresultschema.h"
#include "widgets/toresultitem.h"
#include "widgets/toresultresources.h"
#include "widgets/totabwidget.h"
#include "widgets/totreewidget.h"
#include "widgets/torefreshcombo.h"
#include "widgets/tooutput.h"

#include "editor/toworksheettext.h"
//obsolete #include "core/tovisualize.h"
#include "todescribe.h"
#include "core/toeditmenu.h"

#ifdef TORA_EXPERIMENTAL
#include "parsing/tsqlparse.h"
#endif
#include "parsing/tsqllexer.h"
#include "core/tosyntaxanalyzer.h"
#include "editor/tosyntaxanalyzernl.h"
#include "editor/tosyntaxanalyzeroracle.h"

#include "editor/tosqltext.h"
#include "core/toglobalevent.h"
#include "core/toconfiguration.h"
#include "core/todatabaseconfig.h"
#include "connection/toqmysqlsetting.h"

#include <QtCore/QDebug>
#include <QtCore/QSettings>
#include <QtCore/QTextStream>
#include <QInputDialog>
#include <QProgressDialog>
#include <QtCore/QScopeGuard>
#include <QtGui/QWindow>
#include <QtCore/QElapsedTimer>


namespace ToConfiguration
{
    QVariant Worksheet::defaultValue(int option) const
    {
        switch (option)
        {
            case AutoSaveBool:
                return QVariant((bool)false);
            case CheckSaveBool:
                return QVariant((bool)true);
            case LogAtEndBool:
                return QVariant((bool)true);
            case LogMultiBool:
                return QVariant((bool)true);
            case StatisticsBool:
                return QVariant((bool)false);
            case TimedStatsBool:
                return QVariant((bool)true);
            case DisplayNumberColumnBool:
                return QVariant((bool)true);
            case MoveToErrorBool:
                return QVariant((bool)true);
            case HistoryErrorBool:
                return QVariant((bool)false);
            case ExecLogBool:
                return QVariant((bool)false);
            case ToplevelDescribeBool:
                return QVariant((bool)true);
            case AutoLoad:
                return QVariant(QString(""));
            case KeyboardSchemeInt:
                return QVariant((int)ToadKeys);
            case SubstitutionBool:
                return QVariant((bool)true);
            default:
                Q_ASSERT_X( false, qPrintable(__QHERE__), qPrintable(QString("Context Worksheet un-registered enum value: %1").arg(option)));
                return QVariant();
        }
    }
}

class toWorksheetTool : public toTool
{
    protected:
        virtual const char *iconName(void)
        {
            return "toworksheet";
        }
    public:
        toWorksheetTool()
            : toTool(10, "SQL Editor") { }
        virtual const char *menuItem()
        {
            return "SQL Editor";
        }
        virtual toToolWidget* toolWindow(QWidget *parent, toConnection &connection)
        {
            return new toWorksheet(parent, connection);
        }
        virtual QWidget *configurationTab(QWidget *parent)
        {
            return new toWorksheetSetting(this, parent);
        }
        virtual bool canHandle(const toConnection &)
        {
            return true;
        }
        virtual void closeWindow(toConnection &connection) {};
    private:
        static ToConfiguration::Worksheet s_worksheetConf;
};

static toWorksheetTool WorksheetTool;

ToConfiguration::Worksheet toWorksheetTool::s_worksheetConf;

#define CHUNK_SIZE 31
/** Get an address to a SQL statement in the SGA. The address has the form
 * 'address:hash_value' which are resolved from the v$sqltext_with_newlines
 * view in Oracle.
 * @param conn Connection to get address from
 * @param sql Statement to get address for.
 * @return String with address in.
 * @exception QString if address not found.
 */
static toSQL SQLAddress("Global:Address",
                        "SELECT Address||':'||Hash_Value\n"
                        "  FROM V$SQLText_With_Newlines\n"
                        " WHERE SQL_Text LIKE :f1<char[150]>||'%'",
                        "Get address of an SQL statement");

static toSQL SQLParseSql("toWorksheet:ParseSql",
                         "declare                                                                      "
                         "	 l_cursor number := dbms_sql.open_cursor;                                 "
                         "	 l_offset number := -1 ;                                                  "
                         "begin                                                                        "
                         "    begin                                                                    "
                         "        dbms_sql.parse(  l_cursor, :st<char[32000],in> , dbms_sql.native );  "
                         "    exception when others then                                               "
                         "        l_offset := dbms_sql.last_error_position;                            "
                         "        :msg<char[4000],out> := sqlerrm;                                     "
                         "    end;                                                                     "
                         "    dbms_sql.close_cursor( l_cursor );                                       "
                         "    :off<int,out> := l_offset;                                               "
                         "end;                                                                         "
                         , "Parse Oracle SQL query"
                         , "0800"
                         , "Oracle");


void toWorksheet::viewResources(void)
{
    try
    {
		QString sql_id = Utils::toSQLToSql_Id(m_lastQuery.sql);
		Resources->refreshWithParams(toQueryParams() /*<< sid*/ << sql_id << QString());   // (any cursor of that SQL ID)

		if (LockedConnection)
		{
			toQueryParams sidserial = (*LockedConnection)->sessionId();
			QString sql = toSQL::string("toSGATrace:LongOps", connection());
			sql += " AND b.SID = :sid<int> AND b.SERIAL# = :serial<int> \n";
			sql += " AND b.SQL_ID = :sqlid<char[100]>                   \n";
			LongOps->setSQL(sql);
			LongOps->clearParams();
			LongOps->refreshWithParams(toQueryParams() << sidserial << sql_id);
		}
    }
    TOCATCH
}

void toWorksheet::createActions()
{
    parseAct = new QAction(tr("Check syntax of buffer"), this);
    parseAct->setShortcut(Qt::CTRL | Qt::Key_F9);
    // The keys of Toad, or those TOra always had. Describe (F4), check
    // syntax (Ctrl+F9) and Ctrl+Return for the current statement are the
    // same in both.
    const bool toadKeys = toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::KeyboardSchemeInt).toInt()
                          == ToConfiguration::Worksheet::ToadKeys;
    connect(parseAct, &QAction::triggered, this, &toWorksheet::slotParse);

    executeAct = new QAction(toIcons::icon("execute"),
                             tr("Execute current statement"),
                             this);
    if (toadKeys)
        executeAct->setShortcuts({ QKeySequence(Qt::Key_F9), QKeySequence(Qt::CTRL | Qt::Key_Return) });
    else
        executeAct->setShortcut(Qt::CTRL | Qt::Key_Return);
    connect(executeAct, &QAction::triggered, this, &toWorksheet::slotExecute);

    debugAct = new QAction(toIcons::icon("todebug"), tr("Debug the PL/SQL block at the cursor"), this);
    debugAct->setObjectName("worksheetDebug");
    debugAct->setShortcut(Qt::Key_F11);  // Run in the debugger window: "debug this" in both
    connect(debugAct, &QAction::triggered, this, &toWorksheet::slotDebug);

    executeStepAct = new QAction(toIcons::icon("executestep"),
                                 tr("Step through statements"),
                                 this);
    executeStepAct->setShortcut(toadKeys ? QKeySequence(Qt::SHIFT | Qt::Key_F9) : QKeySequence(Qt::Key_F9));
    connect(executeStepAct, &QAction::triggered, this, &toWorksheet::slotExecuteStep);

    executeAllAct = new QAction(toIcons::icon("executeall"),
                                tr("Execute all statements"),
                                this);
    if (toadKeys)
        executeAllAct->setShortcuts({ QKeySequence(Qt::Key_F5), QKeySequence(Qt::Key_F8) });
    else
        executeAllAct->setShortcut(Qt::Key_F8);
    connect(executeAllAct, &QAction::triggered, this, &toWorksheet::slotExecuteAll);

    refreshAct = new QAction(toIcons::icon("refresh"),
                             tr("Re-execute Last Statement"),
                             this);
    if (toadKeys)
        refreshAct->setShortcut(Qt::SHIFT | Qt::Key_F5);
    else
        refreshAct->setShortcut(QKeySequence::Refresh); // F5
    // once, as it says: it asked for a refresh rate and then ran every N seconds
    connect(refreshAct, &QAction::triggered, this, &toWorksheet::slotReexecute);

    describeAct = new QAction(toIcons::icon("describe"),
                              tr("Describe under cursor"),
                              this);
    describeAct->setShortcut(Qt::Key_F4);
    connect(describeAct, &QAction::triggered, this, &toWorksheet::slotDescribe);

    describeActNew = new QAction(toIcons::icon("sqlid"),
                                 tr("Show the SQL ID of the current statement"),
                                 this);
    describeActNew->setShortcut(Qt::SHIFT | Qt::Key_F4);
    connect(describeActNew, &QAction::triggered, this, &toWorksheet::slotDescribeNew);

    explainAct = new QAction(toIcons::icon("explainplan"),
                             tr("Explain plan of current statement"),
                             this);
    if (toadKeys)
        explainAct->setShortcuts({ QKeySequence(Qt::CTRL | Qt::Key_E), QKeySequence(Qt::Key_F6) });
    else
        explainAct->setShortcut(Qt::Key_F6);
    connect(explainAct, &QAction::triggered, this, &toWorksheet::slotExplainPlan);

    stopAct = new QAction(toIcons::icon("stop"),
                          tr("Stop execution"),
                          this);
    connect(stopAct, &QAction::triggered, this, &toWorksheet::slotStop);
    stopAct->setEnabled(false);

    lockConnectionAct = new QAction(toIcons::icon("lockconnection"),
                                    tr("Lock connection to this worksheet"),
                                    this);
    lockConnectionAct->setCheckable(true);
    connect(lockConnectionAct, &QAction::toggled, this, &toWorksheet::slotLockConnection);

    // The main window has these too, with the shortcuts. Here they are next to Run.
    commitAct = new QAction(toIcons::icon("commit"), tr("Commit"), this);
    commitAct->setToolTip(tr("Commit the changes of this session"));
    commitAct->setEnabled(false);
    connect(commitAct, &QAction::triggered, this, [this]()
    {
        try
        {
            commitChanges();
        }
        TOCATCH
    });

    rollbackAct = new QAction(toIcons::icon("rollback"), tr("Rollback"), this);
    rollbackAct->setToolTip(tr("Roll back the changes of this session"));
    rollbackAct->setEnabled(false);
    connect(rollbackAct, &QAction::triggered, this, [this]()
    {
        try
        {
            rollbackChanges();
        }
        TOCATCH
    });

    outputAct = new QAction(toIcons::icon("tooutput"),
                                    tr("Enable output"),
                                    this);
    outputAct->setCheckable(true);

    connect(outputAct, &QAction::toggled, this, &toWorksheet::slotEnableOutput);

    eraseAct = new QAction(toIcons::icon("eraselog"),
                           tr("Clear execution log"),
                           this);
    connect(eraseAct, &QAction::triggered, this, &toWorksheet::slotEraseLogButton);

    // The pane under the editor: shown from the start, as Toad has it, and
    // hidden or shown again from the View menu
    resultsPaneAct = new QAction(tr("Results Pane"), this);
    resultsPaneAct->setObjectName("worksheetResultsPane");
    resultsPaneAct->setCheckable(true);
    resultsPaneAct->setToolTip(tr("Show or hide the pane under the editor: messages, results, plan, output"));
    connect(resultsPaneAct, &QAction::triggered, this, &toWorksheet::slotResultsPane);

    statisticAct = new QAction(toIcons::icon("clock"),
                               tr("Gather session statistic of execution"),
                               this);
    statisticAct->setCheckable(true);
    connect(statisticAct, &QAction::toggled, this, &toWorksheet::slotEnableStatistic);

    previousAct = new QAction(toIcons::icon("up"),
                              tr("Previous log entry"),
                              this);
    connect(previousAct, &QAction::triggered, this, &toWorksheet::slotExecutePreviousLog);

    nextAct = new QAction(toIcons::icon("down"),
                          tr("Next log entry"),
                          this);
    connect(nextAct, &QAction::triggered, this, &toWorksheet::slotExecuteNextLog);

    saveLastAct = new QAction(toIcons::icon("savelast"),
                              tr("Save last SQL"),
                              this);
    connect(saveLastAct, &QAction::triggered, this, &toWorksheet::slotSaveLast);

    askErrorAct = new QAction(tr("Ask the assistant about the last &error"), this);
    askErrorAct->setToolTip(tr("Put the statement that failed last and what the database said into the field of the assistant's chat"));
    askErrorAct->setEnabled(false);
    connect(askErrorAct, &QAction::triggered, this, [this]()
    {
        if (m_failedWith.isEmpty())
            return;
        toGlobalEventSingle::Instance().sendToAssistant(tr("This statement failed:") + "\n```sql\n" + m_failedSql.trimmed() + "\n```\n"
                                                        + tr("with:") + "\n```\n" + m_failedWith.trimmed() + "\n```\n"
                                                        + tr("Why, and how do I fix it?") + "\n");
    });
}


void toWorksheet::changeEvent(QEvent *event)
{
    toToolWidget::changeEvent(event);
    // Wait until Qt has finished polishing the existing toolbar buttons
    // before moving actions (which replaces their buttons).
    if (event->type() == QEvent::StyleChange && m_worksheetToolbar)
        QMetaObject::invokeMethod(this, &toWorksheet::updateToolbar, Qt::QueuedConnection);
}

void toWorksheet::updateToolbar()
{
    labelToolbarButtons();
}

bool toWorksheet::eventFilter(QObject *watched, QEvent *event)
{
    if (Logging && watched == Logging->viewport() && event->type() == QEvent::Resize)
    {
        // what the time and the duration leave: a little over half to the
        // statement, the rest to its answer, neither under a readable width
        const int room = Logging->viewport()->width() - Logging->columnWidth(2) - Logging->columnWidth(3);
        const int statement = qMax(90, room * 55 / 100);
        Logging->setColumnWidth(0, statement);
        Logging->setColumnWidth(1, qMax(120, room - statement));
    }
    if (event->type() == QEvent::ChildAdded && watched->objectName() == QLatin1String("qt_toolbar_ext_button")
        && watched->parent() == m_worksheetToolbar)
        if (auto *menu = qobject_cast<QMenu*>(static_cast<QChildEvent*>(event)->child()))
            watchOverflow(menu);
    return QWidget::eventFilter(watched, event);
}

void toWorksheet::watchOverflow(QMenu *menu)
{
    connect(menu, &QMenu::aboutToShow, this, &toWorksheet::fillOverflow, Qt::UniqueConnection);
}

void toWorksheet::fillOverflow()
{
    auto *menu = qobject_cast<QMenu*>(sender());
    if (!menu)
        return;
    auto *more = m_worksheetToolbar->findChild<QToolButton*>("qt_toolbar_ext_button", Qt::FindDirectChildrenOnly);
    // outside Flow the two are ordinary items, which Qt lists itself
    if (!more || more->menu() != menu || !m_flowToolbar)
        return;
    menu->removeAction(commitAct);
    menu->removeAction(rollbackAct);
    QWidget *pair = m_flowPair ? m_worksheetToolbar->widgetForAction(m_flowPair) : nullptr;
    if (!pair || pair->isVisible())
        return;
    // in the row's order: before the first listed action that follows the pair
    const QList<QAction*> row = m_worksheetToolbar->actions();
    const qsizetype at = row.indexOf(m_flowPair);
    QAction *before = nullptr;
    for (QAction *listed : menu->actions())
        if (row.indexOf(listed) > at && (!before || row.indexOf(listed) < row.indexOf(before)))
            before = listed;
    menu->insertActions(before, { commitAct, rollbackAct });
}

void toWorksheet::labelToolbarButtons()
{
    const auto label = [this](QAction *action, const QString &name, QString caption)
    {
        auto *button = qobject_cast<QToolButton*>(m_worksheetToolbar->widgetForAction(action));
        // in Flow the transaction pair is one item of its own
        if (!button && m_flowToolbar && (action == commitAct || action == rollbackAct))
            button = action == commitAct ? m_flowCommit : m_flowRollback;
        if (!button)
            return;
        if (button->objectName() != name)
        {
            button->setObjectName(name);
            if (button->testAttribute(Qt::WA_WState_Polished))
            {
                button->style()->unpolish(button);
                button->style()->polish(button);
            }
        }
        if (m_flowToolbar)
        {
            const QString key = action->shortcut().toString(QKeySequence::NativeText);
            if (!key.isEmpty())
                caption += QStringLiteral("  ") + key;
            button->setToolButtonStyle(Qt::ToolButtonTextOnly);
            button->setText(caption);
        }
        else
        {
            // Restore the ordinary toolbar preference and the worksheet's
            // existing exception for Commit and Rollback in icons-only mode.
            Qt::ToolButtonStyle style = m_worksheetToolbar->toolButtonStyle();
            if (style == Qt::ToolButtonIconOnly && (action == commitAct || action == rollbackAct))
                style = Qt::ToolButtonTextBesideIcon;
            button->setToolButtonStyle(style);
            button->setText(action->iconText());
        }
    };
    label(executeAct, QStringLiteral("worksheetRun"), QStringLiteral("▶  ") + tr("Run"));
    label(debugAct, QStringLiteral("worksheetDebugButton"), tr("Debug"));
    label(executeAllAct, QStringLiteral("worksheetRunScript"), tr("Run script"));
    label(explainAct, QStringLiteral("worksheetExplain"), tr("Explain"));
    label(m_focusAction, QStringLiteral("worksheetFocus"), tr("Focus"));
    label(commitAct, QStringLiteral("worksheetCommit"), tr("Commit"));
    label(rollbackAct, QStringLiteral("worksheetRollback"), tr("Rollback"));
}

void toWorksheet::setup(bool autoLoad)
{
    QToolBar *workToolbar = Utils::toAllocBar(this, tr("SQL worksheet"));
    layout()->addWidget(workToolbar);

    workToolbar->addAction(executeAct);
    workToolbar->addAction(debugAct);
    workToolbar->addAction(executeStepAct);
    workToolbar->addAction(executeAllAct);
    workToolbar->addAction(stopAct);
    workToolbar->addAction(lockConnectionAct);

    workToolbar->addSeparator();
    workToolbar->addAction(commitAct);
    workToolbar->addAction(rollbackAct);
    for (QAction *action : { commitAct, rollbackAct })
        if (QToolButton *button = qobject_cast<QToolButton*>(workToolbar->widgetForAction(action)))
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_afterRollback = workToolbar->addSeparator();
    workToolbar->addAction(outputAct);

    workToolbar->addSeparator();
    workToolbar->addAction(refreshAct);

    workToolbar->addSeparator();
    workToolbar->addAction(describeAct);
    workToolbar->addAction(describeActNew);
    workToolbar->addAction(explainAct);

    m_afterExplain = workToolbar->addSeparator();
    workToolbar->addAction(eraseAct);

    workToolbar->addSeparator();
    workToolbar->addAction(statisticAct);
    workToolbar->addWidget(new QLabel(tr("Refresh every") + " ",
                                      workToolbar));
    Refresh = new toRefreshCombo(workToolbar);
    workToolbar->addWidget(Refresh);
    Refresh->setEnabled(false);
    Refresh->setFocusPolicy(Qt::NoFocus);

    // enable refresh button from statisticAct
    connect(statisticAct, &QAction::toggled, Refresh, &QWidget::setEnabled);

    workToolbar->addSeparator();
    workToolbar->addAction(previousAct);
    workToolbar->addAction(nextAct);

    workToolbar->addSeparator();
    InsertSavedMenu = new toEditableMenu(workToolbar);
    InsertSavedMenu->setIcon(
        toIcons::icon("insertsaved"));
    InsertSavedMenu->setTitle(tr("Insert current saved SQL"));
    workToolbar->addAction(InsertSavedMenu->menuAction());
    connect(InsertSavedMenu,
            &QMenu::aboutToShow,
            this,
            &toWorksheet::slotShowInsertSaved);
    connect(InsertSavedMenu,
            &QMenu::triggered,
            this,
            &toWorksheet::slotInsertSaved);
    connect(InsertSavedMenu,
            &toEditableMenu::actionRemoved,
            this,
            &toWorksheet::slotRemoveSaved);

    SavedMenu = new toEditableMenu(workToolbar);
    SavedMenu->setIcon(toIcons::icon("recall"));
    SavedMenu->setTitle(tr("Run current saved SQL"));
    workToolbar->addAction(SavedMenu->menuAction());
    connect(SavedMenu, &QMenu::aboutToShow, this, &toWorksheet::slotShowSaved);
    connect(SavedMenu,
            &QMenu::triggered,
            this,
            &toWorksheet::slotExecuteSaved);
    connect(SavedMenu,
            &toEditableMenu::actionRemoved,
            this,
            &toWorksheet::slotRemoveSaved);

    // the menus open on a click: a menu's button on a toolbar opens it only
    // when held down, so a click on Insert saved and Recall did nothing
    for (QMenu *menu : { static_cast<QMenu*>(InsertSavedMenu), static_cast<QMenu*>(SavedMenu) })
        if (QToolButton *button = qobject_cast<QToolButton*>(workToolbar->widgetForAction(menu->menuAction())))
            button->setPopupMode(QToolButton::InstantPopup);

    workToolbar->addAction(saveLastAct);

    // said where it is seen: the tab keeps its session, by the button or
    // since a statement that changed the session's state
    KeepsSession = new QLabel(tr("This tab keeps its session"), workToolbar);
    KeepsSession->setObjectName("worksheetKeepsSession");
    KeepsSession->setToolTip(tr("Every statement of this tab runs in the same database session, so that what one statement sets "
                                "(ALTER SESSION, SET, USE, package state, temporary tables) holds for the next.\n"
                                "It began with \"Lock connection to this worksheet\", or with a statement that changes the session's state. "
                                "That button releases the session again."));
    // right after the lock button: at the toolbar's end a narrow window
    // moved it into the toolbar's overflow, unseen
    {
        const QList<QAction*> all = workToolbar->actions();
        const int at = all.indexOf(lockConnectionAct);
        KeepsSessionShown = at >= 0 && at + 1 < all.size() ? workToolbar->insertWidget(all.at(at + 1), KeepsSession)
                                                             : workToolbar->addWidget(KeepsSession);
    }
    KeepsSessionShown->setVisible(false);

    workToolbar->addWidget(Started = new QLabel(workToolbar));
    Started->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    Started->setSizePolicy(QSizePolicy(QSizePolicy::MinimumExpanding,
                                       QSizePolicy::Minimum));

    // The schema is chosen in the main toolbar's box, which shows and sets
    // this one's (toMain::bindSchema). Shown here as well it stood on screen
    // twice, so this one stays out of sight and goes on doing the work.
    Schema = new toResultSchema(workToolbar);
    workToolbar->addWidget(Schema)->setVisible(false);
    connect(Schema, &QComboBox::currentTextChanged,
            this, &toWorksheet::slotSchemaChanged);

    Schema->refresh();

    new toChangeConnection(workToolbar);

    m_focusAction = new QAction(tr("Focus"), this);
    m_focusAction->setCheckable(true);
    m_focusAction->setObjectName("worksheetFocusAction");
    m_focusAction->setToolTip(tr("Show the last plan beside the editor without running SQL"));
    m_worksheetToolbar = workToolbar;
    workToolbar->setObjectName(QStringLiteral("worksheetToolbar"));
    // What each of the main actions is for: a look that draws this row its
    // own way finds them by it
    executeAct->setProperty("barRole", "run");
    debugAct->setProperty("barRole", "debug");
    executeAllAct->setProperty("barRole", "script");
    explainAct->setProperty("barRole", "explain");
    stopAct->setProperty("barRole", "stop");
    m_focusAction->setProperty("barRole", "focus");
    commitAct->setProperty("barRole", "commit");
    rollbackAct->setProperty("barRole", "rollback");
    // QToolButton copies the action's icon text again on every change,
    // including when the transaction buttons become enabled or disabled.
    for (QAction *action : { executeAct, debugAct, executeAllAct, explainAct, commitAct, rollbackAct })
        connect(action, &QAction::changed, this, [this]()
        {
            if (m_flowToolbar)
                labelToolbarButtons();
        });
    connect(workToolbar, &QToolBar::toolButtonStyleChanged,
            this, &toWorksheet::updateToolbar, Qt::QueuedConnection);
    updateToolbar();

    RefreshSeconds = 60;
    connect(&RefreshTimer, &QTimer::timeout, this, &toWorksheet::slotRefresh);

    LastID = 0;

    EditSplitter = new QSplitter(Qt::Vertical, this);
    layout()->addWidget(EditSplitter);

    //Editor = new toWorksheetEditor(this, EditSplitter);
    auto *focusSplit = new QSplitter(Qt::Horizontal, EditSplitter);
    focusSplit->setChildrenCollapsible(false);
    Editor = new toWorksheetText(this, focusSplit);
    Editor->setPostgreSqlHighlighting(connection().providerIs("QPSQL"));
    // stop any running query when a file is loaded
    connect(Editor, qOverload<>(&toWorksheetText::fileOpened), this, &toWorksheet::slotStop);
    connect(Editor, &QsciScintilla::modificationChanged, this, &toWorksheet::slotSetCaption);

    ResultTab = new toTabWidget(EditSplitter);

    Current = Result = new toResultTableView(false, true, ResultTab, "ResultTab");
    // a failed statement is shown here, in the Logging tab and the status
    // bar, as a console would: not in a window of warnings (it came twice)
    Result->setErrorsToOwner(true);
    // Refresh of its menu runs the last statement again, as the tab does it
    Result->setOwnerRefresh([this]() { slotReexecute(); }, [this]() { return lastOnlyReads(); });
    // how a PostgreSQL result read in the background stands, under its rows
    Result->setFetchLine(true);
    ResultTab->addTab(Result, tr("&Result"));
    connect(Result, &toResultTableView::done, this, &toWorksheet::slotQueryDone);
    connect(Result, &toResultTableView::stoppedByUser, this, &toWorksheet::slotStoppedByUser);
    // a result read in the background whose reading has ended has nothing
    // left to stop
    connect(Result, &toResultTableView::fetchEnded, this, [this]()
    {
        m_stopBeforeWait = false;
        stopAct->setEnabled(Editor->waitsForStatements());
        // the server ended the session while the rows were read: the next
        // statement takes a new one
        if (LockedConnection && (*LockedConnection)->isBroken())
        {
            if (m_endWaits != EndAsked::None)
            {
                const QString said = m_endWaits == EndAsked::Commit
                                     ? tr("Commit was not run: the server ended the session, and with it the transaction.")
                                     : tr("Rollback was not needed: the server ended the session, and with it the transaction.");
                addLog(said, m_lastQuery.sql);
            }
            m_endWaits = EndAsked::None;
            m_endEvenIfUndone = m_autoCommitWaits = m_fetchChanges = false;
            Result->setWaitingRequest(QString());
            unlockConnection();
            setNeedCommit(false);
            return;
        }
        const EndAsked asked = std::exchange(m_endWaits, EndAsked::None);
        const bool evenUndone = std::exchange(m_endEvenIfUndone, false);
        const bool autoWaited = std::exchange(m_autoCommitWaits, false);
        if (std::exchange(m_fetchChanges, false) && asked == EndAsked::None && !autoWaited)
        {
            try
            {
                setNeedCommit(hasTransaction());
            }
            TOCATCH
        }
        if (asked == EndAsked::None && !autoWaited)
            return;
        Result->setWaitingRequest(QString());
        QString said;
        const toEventQuery::Fetch end = Result->fetchState();
        const bool ran = end == toEventQuery::Fetch::Complete || end == toEventQuery::Fetch::Partial;
        const bool commit = asked == EndAsked::Commit;
        const bool undone = evenUndone && Result->fetchUndone();
        if (asked != EndAsked::None && (ran || undone))
        {
            // the one asked for runs once; a waiting Rollback goes before
            // auto commit, and a waiting Commit is the auto commit too
            try
            {
                commit ? commitChanges() : rollbackChanges();
                said = commit ? tr("Committed: the Commit that waited for the end of the statement ran.")
                              : tr("Rolled back: the Rollback that waited for the end of the statement ran.");
            }
            catch (const QString &failed)
            {
                said = commit ? tr("Commit failed: %1").arg(failed) : tr("Rollback failed: %1").arg(failed);
            }
        }
        else if (evenUndone)
            said = commit ? tr("Commit was not run: the statement could not be undone, so what it changed may wait in the "
                               "transaction with earlier work. Roll back, or check the rows, before you commit.")
                          : tr("Rollback was not run: the statement could not be undone. Press Rollback again to discard "
                               "everything in the transaction.");
        else if (asked != EndAsked::None)
            said = commit ? tr("Commit was not run: the statement did not complete. Earlier changes in the transaction still wait for Commit or Rollback; choose again.")
                          : tr("Rollback was not run: the statement did not complete. Earlier changes in the transaction still wait for Commit or Rollback; choose again.");
        else if (!ran)
            said = tr("Auto commit did not run: the statement did not complete. Earlier changes in the transaction still wait for Commit or Rollback.");
        else
            said = autoCommit();
        if (!said.isEmpty())
        {
            addLog(said, m_lastQuery.sql);
            Utils::toStatusMessage(said.section('\n', 0, 0), false, false);
        }
        try
        {
            setNeedCommit(hasTransaction());
        }
        TOCATCH
    });
    connect(Result, &toResultTableView::fetchStateChanged, this, &toWorksheet::followFetch);
    // the choice waits on the line under the rows: it must be in sight
    connect(Result, &toResultTableView::fetchPaused, this, [this]()
    {
        // the choices are on the line; Stop would choose for the user
        stopAct->setEnabled(false);
        ResultTab->setCurrentWidget(Result);
        slotUnhideResults();
    });
    connect(Result, &toResultTableView::fetchSkipping, this, [this]()
    {
        stopAct->setEnabled(true);
    });
    connect(Result, &toResultTableView::resultClosed, this, [this]()
    {
        Utils::toStatusMessage(tr("Result closed"), false, false);
        try
        {
            setNeedCommit(hasTransaction());
        }
        TOCATCH
    });
    connect(Result, &toResultTableView::requestCanceled, this, [this]()
    {
        if (m_endWaits == EndAsked::None)
            return;
        const bool commit = m_endWaits == EndAsked::Commit;
        m_endWaits = EndAsked::None;
        m_endEvenIfUndone = false;
        Result->setWaitingRequest(QString());
        const QString said = commit ? tr("The Commit that waited was canceled: nothing was committed")
                                    : tr("The Rollback that waited was canceled: nothing was rolled back");
        addLog(said, m_lastQuery.sql);
        Utils::toStatusMessage(said, false, false);
    });
    connect(Result,
            &toResultTableView::firstResult,
            this,
            &toWorksheet::slotFirstResult);
    connect(Result, &toResultTableView::modelChanged, this, &toWorksheet::slotRefreshModel);
    connect(Result,
            &toResultTableView::firstResult,
            this,
            qOverload<const QString &, const toConnection::exception &, bool>(&toWorksheet::slotUnhideResults));

    Columns = new toResultCols(ResultTab, "description");
    ResultTab->addTab(Columns, tr("&Columns"));
    Columns->hide();
    ResultTab->setTabEnabled(ResultTab->indexOf(Columns), false);

    Plan = new toResultPlanExplain(ResultTab);
    Plan->setRelatedAction(explainAct);
    auto *planFlow = new toPlanFlow(focusSplit);
    planFlow->hide();
    connect(Plan, &toResultPlanAbstr::planChanged, planFlow, &toPlanFlow::attach);
    connect(m_focusAction, &QAction::toggled, this, [focusSplit, planFlow, first = true](bool show) mutable {
        planFlow->setVisible(show);
        if (show && first)
        {
            const int half = focusSplit->width() / 2;
            focusSplit->setSizes({half, half});
            first = false;
        }
    });
    ResultTab->addTab(Plan, tr("E&xecution plan"));

    ResourceSplitter = new QSplitter(Qt::Vertical, ResultTab);
    Resources = new toResultResources(ResourceSplitter);

    LongOps = new toResultTableView(true, true, ResourceSplitter);
    // the statement's figures get most of the page; long operations, rare, the rest
    ResourceSplitter->setStretchFactor(0, 3);
    ResourceSplitter->setStretchFactor(1, 1);
    ResourceSplitter->setSizes({ 3000, 1000 });

    //obsolete Visualize = new toVisualize(Result, ResultTab);
    // ResultTab->addTab(Visualize, tr("&Visualize"));
    ResultTab->addTab(ResourceSplitter, tr("&Information"));

    StatTab = new QWidget(ResultTab);
    QVBoxLayout *box = new QVBoxLayout;

    QToolBar *stattool = Utils::toAllocBar(StatTab, tr("Worksheet Statistics"));

    stattool->addAction(toIcons::icon("filesave"),
                        tr("Save statistics for later analysis"),
                        this,
                        &toWorksheet::slotSaveStatistics);

    QLabel *statlabel = new QLabel(stattool);
    stattool->addWidget(statlabel);

    box->addWidget(stattool);

    QSplitter *splitter = new QSplitter(Qt::Horizontal, StatTab);
    Statistics = new toResultStats(true, splitter);
    Statistics->setRelatedAction(statisticAct);

#ifdef TORA_EXPERIMENTAL
    WaitChart = new toResultBar(splitter);
    try
    {
        WaitChart->setSQL(toSQL::sql("toSession:SessionWait"));
    }
    catch (...)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
    }
    WaitChart->setTitle(tr("Wait states"));
    WaitChart->setYPostfix(QString::fromLatin1("ms/s"));
    WaitChart->setSamples(-1);
    // TODO: there is no method toResult::changeParams(QString const &, ...)
    // it was renamed to refreshWithParams(toQueryParams const&)
    connect(Statistics, SIGNAL(sessionChanged(const QString &)),
            WaitChart, SLOT(changeParams(const QString &)));

    IOChart = new toResultBar(splitter);
    try
    {
        IOChart->setSQL(toSQL::sql("toSession:SessionIO"));
    }
    catch (...)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
    }
    IOChart->setTitle(tr("I/O"));
    IOChart->setYPostfix(tr("blocks/s"));
    IOChart->setSamples(-1);
    // TODO: there is no method toResult::changeParams(QString const &, ...)
    // it was renamed to refreshWithParams(toQueryParams const&)
    connect(Statistics, SIGNAL(sessionChanged(const QString &)),
            IOChart, SLOT(changeParams(const QString &)));
#endif
    box->setSpacing(0);
    box->setContentsMargins(0, 0, 0, 0);
    box->addWidget(splitter);
    StatTab->setLayout(box);

    ResultTab->addTab(StatTab, tr("&Statistics"));
    ResultTab->setTabEnabled(ResultTab->indexOf(StatTab), false);

    // Toad's name: every statement run, with what it did or the error
    Logging = new toListView(ResultTab);
    ResultTab->addTab(Logging, tr("&Messages"));
    Logging->addColumn(tr("SQL"));
    Logging->addColumn(tr("Result"));
    Logging->addColumn(tr("Timestamp"));
    Logging->addColumn(tr("Duration"));
    Logging->setColumnAlignment(3, Qt::AlignRight);
    // room for a statement and its answer from the start; the time and the duration as wide as they are
    Logging->header()->setStretchLastSection(false);
    // the statement and its answer share the room there is (see eventFilter):
    // in a narrow pane the answer still shows, and after a wide one too
    Logging->header()->setMinimumSectionSize(60);
    Logging->setColumnWidth(0, 520);
    Logging->setColumnWidth(1, 340);
    Logging->viewport()->installEventFilter(this);
    Logging->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    Logging->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    Logging->setSelectionMode(toTreeWidget::Single);
    connect(Logging, qOverload<toTreeWidgetItem *>(&toListView::selectionChanged), this, &toWorksheet::slotExecuteLog);
    LastLogItem = NULL;

    Output = new toOutputWidget(this);
    ResultTab->addTab(Output, tr("Output"));

    // Toad's name too: what each statement of Run Script gave, as SQL*Plus
    // would write it: the rows of its queries as text, counts, errors
    ScriptOutput = new QPlainTextEdit(ResultTab);
    ScriptOutput->setObjectName(QStringLiteral("scriptOutput"));
    ScriptOutput->setReadOnly(true);
    ScriptOutput->setLineWrapMode(QPlainTextEdit::NoWrap);
    ScriptOutput->setFont(toEditorTheme::fixedFont());
    ScriptOutput->setPlaceholderText(tr("Run Script (%1) writes here what each statement gave").arg(QStringLiteral("F5")));
    ResultTab->addTab(ScriptOutput, tr("Script Output"));

    // the program's log, where the other answers are read: the Logging panel shows the same
    toLogPane *log = new toLogPane(ResultTab);
    log->setObjectName("worksheetLog");
    ResultTab->addTab(log, tr("Log"));
    Trace = new toWorksheetTrace(*this);
    toResultFlow::attach(ResultTab, Result);

    connect(ResultTab, &QTabWidget::currentChanged,
            this, &toWorksheet::slotChangeResult);

    if (autoLoad && !toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::AutoLoad).toString().isEmpty())
    {
        Editor->editOpen(toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::AutoLoad).toString());
    }

    ToolMenu = NULL;

    try
    {
        if (connection().providerIs("Oracle"))
        {
            if (toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::StatisticsBool).toBool())
            {
                statisticAct->setChecked(true);
            }
        }
        else
            statisticAct->setEnabled(false);
    }
    TOCATCH;

    connect(this, qOverload<>(&toWorksheet::connectionChange), this, &toWorksheet::slotConnectionChanged);
    // Debug follows the connection, and the statement the cursor is in
    m_debugCheck.setSingleShot(true);
    m_debugCheck.setInterval(200);
    connect(&m_debugCheck, &QTimer::timeout, this, &toWorksheet::updateDebugAct);
    connect(Editor, &QsciScintilla::cursorPositionChanged, this, [this] { DiscardedAtClose = false; m_debugCheck.start(); });
    connect(Editor, &QsciScintilla::selectionChanged, this, [this] { DiscardedAtClose = false; m_debugCheck.start(); });
    // Text put in by a tool or the assistant can leave the cursor where it
    // was; the statements found anew decide again too
    connect(Editor, &QsciScintilla::textChanged, this, [this] { DiscardedAtClose = false; ++TextRevision; m_debugCheck.start(); });
    connect(Editor, &toSqlText::statementsFound, this, [this] { DiscardedAtClose = false; m_debugCheck.start(); });
    connect(this, qOverload<>(&toWorksheet::connectionChange), this, &toWorksheet::updateDebugAct);
    updateDebugAct();

    connect(&Poll, &QTimer::timeout, this, &toWorksheet::slotPoll);
    connect(this, qOverload<>(&toWorksheet::connectionChange), this, &toWorksheet::slotChangeConnection);
    // an action that waits for the statements of the text can be stopped
    connect(Editor, &toSqlText::waitingForStatements, this, [this](bool waiting)
    {
        if (waiting)
            m_stopBeforeWait = stopAct->isEnabled();
        stopAct->setEnabled(waiting || m_stopBeforeWait);
    });

    ///setFocusProxy(Editor);

    // Show results immediately for status messages. Restore only explicit user
    // splits because older versions saved the default split on every close.
    QSettings s;
    s.beginGroup("toWorksheet");
    int upper = 20, lower = 30;
    if (s.value("EditSplitterSet", false).toBool())
    {
        upper = s.value("EditSplitterSizes0", upper).toInt();
        lower = s.value("EditSplitterSizes1", lower).toInt();
        if (upper <= 0 || lower <= 0)
            upper = 20, lower = 30;
    }
    s.endGroup();
    EditSplitterSizes << upper << lower;
    EditSplitter->setSizes(EditSplitterSizes);
    connect(EditSplitter, &QSplitter::splitterMoved, this, [this]()
    {
        // moved by hand (setSizes does not come here)
        if (EditSplitter->sizes().value(1) <= 0)
            return;
        QSettings set;
        set.beginGroup("toWorksheet");
        set.setValue("EditSplitterSet", true);
        set.setValue("EditSplitterSizes0", EditSplitter->sizes()[0]);
        set.setValue("EditSplitterSizes1", EditSplitter->sizes()[1]);
        set.endGroup();
    });

    slotSetCaption();
}

toWorksheet::toWorksheet(QWidget *main, toConnection &connection, bool autoLoad)
    : toToolWidget(WorksheetTool, "worksheet.html", main, connection, "toWorksheet")
    , CurrentTab(NULL)
    , ResultModel(NULL)
    , lockConnectionActClicked(false)
{
    createActions();
    setup(autoLoad);
}

void toWorksheet::slotWindowActivated(toToolWidget *widget)
{
    if (!widget)
        return;

    if (widget == this)
    {
        if (!ToolMenu)
        {
            ToolMenu = new QMenu(tr("Edit&or"), this);

            ToolMenu->addAction(executeAct);
            ToolMenu->addAction(debugAct);
            ToolMenu->addAction(executeStepAct);
            ToolMenu->addAction(executeAllAct);
            ToolMenu->addAction(stopAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(refreshAct);
            ToolMenu->addAction(parseAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(describeAct);
            ToolMenu->addAction(describeActNew);
            ToolMenu->addAction(explainAct);
            ToolMenu->addAction(m_focusAction);
            ToolMenu->addAction(statisticAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(SavedMenu->menuAction());

            ToolMenu->addAction(saveLastAct);
            ToolMenu->addAction(askErrorAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(previousAct);
            ToolMenu->addAction(nextAct);
            ToolMenu->addAction(eraseAct);

            toGlobalEventSingle::Instance().addCustomMenu(ToolMenu);
        }

        // disabled. can cause infinite loop on some window systems
        // depending on the timing.
        // Editor->setFocus();
        //        if (Editor)
        Editor->setFocus(Qt::ActiveWindowFocusReason);

        // must set correct schema every time so having two worksheets
        // on different schemas works properly.
#ifndef QT_DEBUG
        // This method is called whenever Tora gets focus,
        // this makes debugging pretty anyoning
        if (Schema)
            Schema->update();
#endif
    }
    else
    {
        delete ToolMenu;
        ToolMenu = NULL;
    }
}

void toWorksheet::slotConnectionChanged(void)
{
    try
    {
        delete ToolMenu;
        ToolMenu = NULL;
        slotWindowActivated(this);
    }
    TOCATCH;
}

bool toWorksheet::checkSave()
{
    using namespace ToConfiguration;

    if (!Editor->isModified() || DiscardedAtClose)
        return true;

    if (!toConfigurationNewSingle::Instance().option(Worksheet::CheckSaveBool).toBool())
        return true;

    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::AutoSaveBool).toBool() && !Editor->filename().isEmpty())
    {
        if (Utils::toWriteFile(Editor->filename(), Editor->text()))
        {
            Editor->setModified(false);
            return true;
        }
        else
        {
            return false;
        }
    }

    // CheckSave is true
    // AutoSave is false or Editor->filemame is empty
    // Display file save dialog
    QString description;
    try
    {
        description = connection().description();
    }
    catch (...)
    {
        description = QString::fromLatin1("unknown connection");
    }

    // grab focus so user can see file and decide to save
    setFocus(Qt::OtherFocusReason);

    QString str = tr("Save changes to editor for %1?").arg(description);
    if (!Editor->filename().isEmpty())
        str += QString::fromLatin1("\n(%1)").arg(Editor->filename());

    int ret = TOMessageBox::information(
                  this,
                  "Save File",
                  str,
                  QMessageBox::Save |
                  QMessageBox::Discard |
                  QMessageBox::Cancel);

    switch (ret)
    {
        case QMessageBox::Save:
            {
                // Editor->filename is empty => show filesave dialog
                if (Editor->filename().isEmpty())
                {
                    // Ask user for desired filename
                    Editor->setFilename(Utils::toSaveFilename(Editor->filename(),
                                        QString(),
                                        this));
                    // Try to save the workseet text into file
                    if (Utils::toWriteFile(Editor->filename(), Editor->text()))
                    {
                        Editor->setModified(false);
                        toGlobalEventSingle::Instance().addRecentFile(Editor->filename());
                        return true;
                    }

                    // if Editor's filename is still empty => file save dialog failed
                    if (Editor->filename().isEmpty())
                    {
                        return false;
                    }

                    // Try to save the workseet text into file
                    if (Utils::toWriteFile(Editor->filename(), Editor->text()))
                    {
                        Editor->setModified(false);
                        return true;
                    }
                    return false;
                }
                else
                {
                    if (Utils::toWriteFile(Editor->filename(), Editor->text()))
                    {
                        Editor->setModified(false);
                        return true;
                    }
                    else
                    {
                        return false;
                    }
                }
            }
            break;
        case QMessageBox::Discard:
            {
                // Asked once for a close. The text stays marked as changed
                // (an editor cannot be marked so again), for a close that
                // is canceled further on.
                DiscardedAtClose = true;
                return true;
            }
        default: // QMessageBox::Cancel
            return false;
    }
}

bool toWorksheet::slotClose()
{
    if (Statistics)
    {
        Statistics->close();
        delete Statistics;
        Statistics = NULL;
    }

    // before a question here lets the answer of the editor's thread in
    dropPending();
    // closing the window comes back here through its close event
    const bool outer = !Closing;
    if (outer && !(Trace && Trace->closingTab()))
        DiscardedAtClose = false;
    if (!checkSave())
        return false;
    if (Trace && !Trace->closeAfterStop())
    {
        if (!Trace->closingTab())
            DiscardedAtClose = false;
        return false;
    }

    // rows being skipped belong to a statement whose changes the user chose
    // to keep: the tab does not undo them on its way out
    if (Result->fetchState() == toEventQuery::Fetch::Skipping)
    {
        Utils::toStatusMessage(tr("The rows of the last statement are still being skipped: wait for the end, or press "
                                  "Stop and choose on the line under the rows, then close"), false, false);
        if (outer)
            DiscardedAtClose = false;
        return false;
    }
    Closing = true;
    // a statement that may have written and still holds its rows is undone
    // first, and the undo is confirmed, before earlier work is asked about
    const toEventQuery::Fetch state = Result->fetchState();
    if (state == toEventQuery::Fetch::Paused || (state == toEventQuery::Fetch::Reading && m_fetchChanges))
    {
        Result->slotStop();
        QElapsedTimer waited;
        waited.start();
        while ((Result->fetchState() == toEventQuery::Fetch::Paused || Result->fetchState() == toEventQuery::Fetch::Reading)
                && waited.elapsed() < 30000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        if (!Result->fetchUndone())
            m_unlockNote = tr("The last statement could not be undone: what it changed may wait in the transaction "
                              "with earlier work.\n\n");
    }
    Result->slotStop();
    unlockConnection();
    m_unlockNote.clear();
    const bool closed = !LockedConnection && toToolWidget::close();
    if (outer)
    {
        Closing = false;
        // not closed (Cancel at the transaction's question): "Discard"
        // was an answer for that close only
        if (!closed)
            DiscardedAtClose = false;
    }
    return closed;
}

void toWorksheet::slotSchemaChanged(const QString &)
{
    if (Trace && Trace->busy())
        return;
    dropPending();
}

// The box and the tab show the schema the server says the session is in. It
// is there already: nothing is sent for it, which on PostgreSQL would put
// TOra's search path in the place of the user's. A schema picked since the
// statement was sent is newer than the answer and stays (lockConnection).
void toWorksheet::followSession()
{
    if (!LockedConnection || !(*LockedConnection).SchemaInitialized || (*LockedConnection).Schema != schema())
        return;
    const QString now = (*LockedConnection)->schema();
    if (now.isEmpty() || now == schema())
        return;
    (*LockedConnection).Schema = now;
    Schema->setSelected(now);
    Schema->refresh();
}

void toWorksheet::closeEvent(QCloseEvent *event)
{
    // (the split is saved when the user moves it, not here: closing an
    // editor wrote the default as if it had been chosen)

    if (slotClose())
        event->accept();
    else
        event->ignore();
}

void toWorksheet::focusInEvent(QFocusEvent *e)
{
    qDebug() << ">>> toWorksheet::focusInEvent" << this;
    super::focusInEvent(e);
}

void toWorksheet::focusOutEvent(QFocusEvent *e)
{
    qDebug() << ">>> toWorksheet::focusOutEvent" << this;
    super::focusOutEvent(e);
}

void toWorksheet::handle(QObject *obj, QMenu *menu)
{
    QString name = obj->objectName();

    if (toWorksheetText* t = dynamic_cast<toWorksheetText*>(obj))
    {
        Q_UNUSED(t);
        menu->addSeparator();
        menu->addAction(executeAct);
        if (debugAct->isVisible())
            menu->addAction(debugAct);
        menu->addAction(executeStepAct);
        menu->addAction(executeAllAct);
        menu->addAction(refreshAct);

        menu->addSeparator();

        menu->addAction(describeAct);
        menu->addAction(describeActNew);
        menu->addAction(explainAct);

        menu->addSeparator();

        menu->addAction(stopAct);

        menu->addSeparator();

        menu->addAction(SavedMenu->menuAction());
        menu->addAction(InsertSavedMenu->menuAction());
        menu->addAction(saveLastAct);
	}
	else if (obj == Result)
	{
		//TODO CopyAsSQLValue
	}
}

toWorksheet::~toWorksheet()
{
}

void toWorksheet::setNeedCommit(bool needCommit)
{
    // a statement that changes rows and whose rows are still read: what it
    // did waits for a Commit or Rollback, which waits for its end
    if (m_fetchChanges)
    {
        const toEventQuery::Fetch fetch = Result->fetchState();
        needCommit = needCommit || fetch == toEventQuery::Fetch::Reading || fetch == toEventQuery::Fetch::Paused
                     || fetch == toEventQuery::Fetch::Skipping;
    }
    commitAct->setEnabled(needCommit);
    rollbackAct->setEnabled(needCommit);
    Utils::toHighlightAction(commitAct, needCommit);
    toGlobalEventSingle::Instance().setNeedCommit(this, needCommit);
}

bool toWorksheet::working() const
{
    // an Execute that waits for the statements of the text has begun too
    // a result waiting for a choice, skipping, or reading a changing
    // statement holds the session as a running statement does
    return (Trace && Trace->busy()) || m_scriptProgress || Editor->waitsForStatements() || (stopAct->isEnabled() && !m_FirstDataReceived)
           || !resultHeld().isEmpty();
}

// Pin the session before changing its state so subsequent statements see the
// same settings, schema and temporary objects.
void toWorksheet::keepSession(const QString &sql)
{
    if (!LockedConnection)
        return;
    toScriptSplit::Dialect dialect = toScriptSplit::Oracle;
    if (connection().providerIs("QMYSQL"))
        dialect = toScriptSplit::MySql;
    else if (connection().providerIs("QPSQL"))
        dialect = toScriptSplit::Postgres;
    if (!toSessionState::changes(sql, dialect))
        return;
    // and nobody else gets this session after the tab: what the statement
    // set would be there for them, and nothing puts a session back as it
    // was. It is closed when the tab lets go of it.
    (*LockedConnection)->setAltered();
    if (lockConnectionActClicked)
        return;
    lockConnectionActClicked = true;
    const bool blocked = lockConnectionAct->blockSignals(true);
    lockConnectionAct->setChecked(true);
    lockConnectionAct->blockSignals(blocked);
    showKept();
}

void toWorksheet::showKept()
{
    if (KeepsSessionShown)
        KeepsSessionShown->setVisible(lockConnectionActClicked && LockedConnection);
}

toWorksheet::Work toWorksheet::work() const
{
    Work now;
    now.working = working();
    now.session = m_sessionIds;
    now.sql = m_workSql;
    now.seconds = now.working && Time.isValid() ? Time.elapsed() / 1000 : 0;
    return now;
}

bool toWorksheet::hasTransaction() const
{
    if (!LockedConnection)
        return false;
    // Use the cached status while the session is busy. An Oracle status query
    // would block the UI behind the running statement.
    if (working())
        return m_transactionSeen;
    m_transactionSeen = (*LockedConnection)->hasTransaction();
    return m_transactionSeen;
}

bool toWorksheet::endWhenFetched(EndAsked asked)
{
    const toEventQuery::Fetch state = Result->fetchState();
    if (state != toEventQuery::Fetch::Reading && state != toEventQuery::Fetch::Skipping && state != toEventQuery::Fetch::Paused)
        return false;
    const bool commit = asked == EndAsked::Commit;
    if (m_endWaits != EndAsked::None)
    {
        Utils::toStatusMessage(m_endWaits == EndAsked::Commit
                               ? tr("A Commit already waits for the end of the statement; Cancel it on the line under the rows first")
                               : tr("A Rollback already waits for the end of the statement; Cancel it on the line under the rows first"),
                               false, false);
        return true;
    }
    if (state == toEventQuery::Fetch::Paused)
    {
        // the open choice comes first: the commit or rollback follows it
        QMessageBox box(QMessageBox::Question, commit ? tr("Commit") : tr("Rollback"),
                        commit ? tr("The last statement may have changed data and waits for your choice on the line under "
                                    "its rows. Choose what happens to it; the commit follows.")
                               : tr("The last statement may have changed data and waits for your choice on the line under "
                                    "its rows. Choose what happens to it; the rollback follows."),
                        QMessageBox::NoButton, this);
        box.setObjectName("worksheetEndQuestion");
        box.setProperty("assistantGate", true);
        const bool skipped = Result->fetchSkipped() > 0;
        QPushButton *read = nullptr;
        if (Result->fetchOffersRead())
        {
            read = box.addButton(commit ? tr("Read Remaining Rows, Then Commit") : tr("Read Remaining Rows, Then Roll Back"),
                                 QMessageBox::AcceptRole);
            read->setObjectName("endRead");
        }
        QPushButton *skip = box.addButton(skipped ? (commit ? tr("Continue Skipping, Then Commit") : tr("Continue Skipping, Then Roll Back"))
                                          : (commit ? tr("Keep Changes, Skip Remaining Rows, Then Commit")
                                                    : tr("Keep Changes, Skip Remaining Rows, Then Roll Back")),
                                          QMessageBox::AcceptRole);
        skip->setObjectName("endSkip");
        QPushButton *undo = box.addButton(commit ? tr("Cancel and Undo, Then Commit") : tr("Cancel and Undo, Then Roll Back"),
                                          QMessageBox::AcceptRole);
        undo->setObjectName("endUndo");
        QPushButton *cancel = box.addButton(QMessageBox::Cancel);
        cancel->setObjectName("endCancel");
        box.setDefaultButton(cancel);
        // (what is undone or rolled back is gone: see toquestion.h)
        toQuestion::destroys(undo);
        if (!commit)
        {
            toQuestion::destroys(read);
            toQuestion::destroys(skip);
        }
        toQuestion::exec(&box);
        QAbstractButton *pressed = box.clickedButton();
        // the choice may have been taken on the line meanwhile
        if (!pressed || pressed == cancel || Result->fetchState() != toEventQuery::Fetch::Paused)
        {
            if (pressed && pressed != cancel)
                Utils::toStatusMessage(tr("The statement's state changed meanwhile: nothing was done; press %1 again")
                                       .arg(commit ? tr("Commit") : tr("Rollback")), false, false);
            return true;
        }
        m_endWaits = asked;
        m_endEvenIfUndone = pressed == undo;
        Result->setWaitingRequest(commit ? tr("Commit waits for the end of the statement.") : tr("Rollback waits for the end of the statement."));
        Result->chooseFetch(pressed == read ? toEventQuery::Choice::ReadRemaining
                            : pressed == skip ? toEventQuery::Choice::KeepAndSkip : toEventQuery::Choice::CancelAndUndo);
        return true;
    }
    m_endWaits = asked;
    m_endEvenIfUndone = false;
    Result->setWaitingRequest(commit ? tr("Commit waits for the rows still being read.") : tr("Rollback waits for the rows still being read."));
    Utils::toStatusMessage(commit ? tr("Commit waits for the end of the statement whose rows are being read")
                           : tr("Rollback waits for the end of the statement whose rows are being read"), false, false);
    return true;
}

void toWorksheet::commitChanges()
{
    if (Trace && Trace->blocksCommand())
        return;
    // a worksheet that has run nothing has no session of its own: nothing to
    // commit (asked for anyway, it took TOra down)
    if (!LockedConnection)
    {
        Utils::toStatusMessage(tr("This worksheet has nothing to commit"), false, false);
        setNeedCommit(false);
        return;
    }
    // one command on the session at a time: not while its rows are read
    if (endWhenFetched(EndAsked::Commit))
        return;
    (*LockedConnection)->commit();
    followSession();
    if (!lockConnectionActClicked && !(Trace && Trace->holds()))
        unlockConnection();
    else
        setNeedCommit(this->hasTransaction());
}

void toWorksheet::rollbackChanges()
{
    if (Trace && Trace->blocksCommand())
        return;
    if (!LockedConnection)
    {
        Utils::toStatusMessage(tr("This worksheet has nothing to roll back"), false, false);
        setNeedCommit(false);
        return;
    }
    if (endWhenFetched(EndAsked::Rollback))
        return;
    (*LockedConnection)->rollback();
    followSession();
    if (!lockConnectionActClicked && !(Trace && Trace->holds()))
        unlockConnection();
    else
        setNeedCommit(this->hasTransaction());
}

toWorksheetText* toWorksheet::editor(void)
{
    return Editor;
}

bool toWorksheet::canHandle(const toConnection &)
{
    return true;
}

void toWorksheet::slotChangeResult(int index)
{
    QWidget *widget = ResultTab->widget(index);
    if (!widget)
        return;

    CurrentTab = widget;
    if (!m_lastQuery.sql.isEmpty())
    {
        if (CurrentTab == Plan)
        {
            // MySQL explains queries and DML alone; the last statement may
            // have been DDL (one the assistant ran, say)
            static const QRegularExpression explainable(QStringLiteral("^\\s*\\(*\\s*(SELECT|WITH|INSERT|UPDATE|DELETE|REPLACE|TABLE)\\b"),
                                                        QRegularExpression::CaseInsensitiveOption);
            if (!connection().providerIs("QMYSQL") || explainable.match(m_lastQuery.sql).hasMatch())
                Plan->queryPlanTable(toQueryParams() << m_lastQuery.sql);
        }
        else if (CurrentTab == ResourceSplitter)
            viewResources();
        else if (CurrentTab == Statistics && Result->running())
            Statistics->slotRefreshStats(false);
    }
}

void toWorksheet::slotRefresh(void)
{
    if (!(Trace && Trace->busy()) && !m_lastQuery.sql.isEmpty())
        query(m_lastQuery, Normal, DontSelectQueryEnum);
    if (RefreshSeconds > 0)
    {
        RefreshTimer.setSingleShot(true);
        RefreshTimer.start(RefreshSeconds * 1000);
    }
}

bool toWorksheet::describe(toSyntaxAnalyzer::statement const& query)
{
	static QRegularExpression desc("\\s*DESC(R(I(B(E)?)?)?)?\\s+", QRegularExpression::CaseInsensitiveOption);

	if (!query.firstWord.startsWith("DESC", Qt::CaseInsensitive))
		return false;

	QRegularExpressionMatch descMatch = desc.match(query.sql);
	int pos = descMatch.capturedStart();
	if (pos == -1)
		return false;

	Editor->gotoPosition(query.posFrom + descMatch.capturedLength());
	slotDescribe();
	return true;
}

QString toWorksheet::schema() const
{
    // The schema chosen for the tab. What its box shows while the list of
    // schemas is read decides nothing.
    const QString chosen = Schema->selected();
    // (a provider without schemas has a word for that in the box)
    return chosen == QLatin1String("unsupported") ? Schema->currentText() : chosen;
}

static toSQL SQLCheckMySQLRoutine("toWorksheet:CheckRoutine",
                                  "select count(1)\n"
                                  "from information_schema.routines\n"
                                  "where routine_name = :f1<char[101]>\n"
                                  "  and lower(routine_type) = :f2<char[101]>\n"
                                  "  and routine_schema = :f3<char[101]>",
                                  "Check if routine exists in MySQL",
                                  "0500",
                                  "QMYSQL");

static toSQL SQLDropMySQLRoutine("toWorksheet:DropRoutine",
                                 "drop :f1<noquote> if exists :f2<noquote>;",
                                 "Drop MySQL routine if it exists",
                                 "0500",
                                 "QMYSQL");

// MySQL does not support replacing currently existing routines. Trying to create existing
// routine raises exception. Therefore when creating a routine a previous one should be
// dropped first.
// There is a configuration option in MySQL settings section on how exactly this feature
// should behave:
//   0 - do nothing
//   1 - drop before creating
//   2 - drop before creating (if exists)
//   3 - ask
//   4 - ask (if exists)
void toWorksheet::mySQLBeforeCreate(QString &chk)
{
    // whether routine exists must checked if config is set to 2 (drop if exists) and 4 (ask if exists)
    bool check = (toConfigurationNewSingle::Instance().option(ToConfiguration::MySQL::BeforeCreateActionInt).toInt() % 2 == 0);
    // whether to ask or drop automatically if config is set to 3 (ask) and 4 (ask if exists)
    bool ask = (toConfigurationNewSingle::Instance().option(ToConfiguration::MySQL::BeforeCreateActionInt).toInt() > 2);
    bool answerYes;

    // do a "poor mans" parsing as we do not actually need to parse everything
    chk.replace("(", " ");
    chk.replace("\n", " ");
    QStringList tok = chk.split(" ", Qt::SkipEmptyParts);

    // only for "create" statements
    if (tok[0] == "create")
    {
        int i;
        if (tok[1].startsWith("definer="))
            i = 1;
        else
            i = 0;

        // only for create function|procedure statements (not for create table|index etc...)
        if (tok[1 + i] == "function" || tok[1 + i] == "procedure")
        {
            int c = 1; // count of existing routines (would logically be 0 or 1)

            try
            {
                if (check)
                {
                    // Check if this routine actually exists in database
                    toQueryParams param;
                    toConnectionSubLoan conn(connection());
                    param << toQValue(tok[2 + i].remove('`')); // routine name
                    param << toQValue(tok[1 + i]); // routine type (procedure or function)
                    param << toQValue(schema());
                    toQuery query(conn, /*toQuery::Long,*/ SQLCheckMySQLRoutine, param);
                    c = query.readValue().toInt(); // 1 - exists, 0 - does not exist
                }

                if (c == 1)
                {
                    if (ask)
                        answerYes = (Utils::toAskUser(this, QMessageBox::Information, tr("Drop routine?"), tr("Do you want to drop %1 %2?").arg(tok[1 + i]).arg(tok[2 + i]), QStringList() << tr("&Drop") << tr("Leave it and continue"), 0, -1, { 0 }) == 0);
                    else
                        answerYes = true;

                    if (answerYes)
                    {
                        toQueryParams param;
                        toConnectionSubLoan conn(connection());
                        param << toQValue(tok[1 + i]); // routine type (procedure or function)
                        param << toQValue(tok[2 + i]); // routine name
                        // Note that if routine creation is not successfull you will be left without any routine!
                        toQuery query(conn, /*toQuery::Long,*/ SQLDropMySQLRoutine, param);
                    }
                }
            }
            TOCATCH;
        }
    }
} // mySQLBeforeCreate

QSharedPointer<toConnectionSubLoan> toWorksheet::assistantLoan()
{
    if (working() || (Trace && Trace->holds() && !Trace->recording()))
        return {};
    lockConnection();
    if (!LockedConnection || !connection().providerIs("Oracle"))
        return LockedConnection;
    // Queued assistant jobs on this session share the same lease. Stop
    // waits until the last job, including its schema lookup, lets go.
    if (auto use = assistantUse.toStrongRef(); use && use.data() == LockedConnection.data())
        return use;
    // The assistant can have more calls queued even between queries.
    // Track its lease separately from the worksheet's own reference.
    QSharedPointer<toConnectionSubLoan> lease(LockedConnection.data(),
        [held = LockedConnection](toConnectionSubLoan *) mutable { held.clear(); });
    assistantUse = lease;
    return lease;
}

void toWorksheet::assistantRan()
{
    try
    {
        setNeedCommit(this->hasTransaction());
    }
    catch (...)
    {
    }
}

toWorksheet::OfAssistant::OfAssistant(toWorksheet *sheet, bool on)
    : Sheet(sheet)
{
    if (Sheet)
        Before = std::exchange(Sheet->m_ofAssistant, on);
}

toWorksheet::OfAssistant::~OfAssistant()
{
    // (what was started may have closed the worksheet)
    if (Sheet)
        Sheet->m_ofAssistant = Before;
}

void toWorksheet::runForAssistant(const QString &sql, toSyntaxAnalyzer::statementClassEnum type,
                                  std::function<void(bool, const QString &)> done)
{
    // The statement is made here from the text itself. The editor's
    // analyzer is not asked: it reads statements out of the editor by their
    // lines, which would run whatever stands there.
    toSyntaxAnalyzer::statement statement;
    statement.sql = sql;
    statement.firstWord = sql.trimmed().section(QRegularExpression("\\s"), 0, 0).toUpper();
    statement.statementType = type;
    statement.posFrom = statement.posTo = 0;
    statement.one = true;
    statement.notInEditor = true;
    if (sql.trimmed().isEmpty())
    {
        done(true, tr("there is no statement"));
        return;
    }
    // asked again here: a question may have been open since the caller looked
    if (working())
    {
        const QString held = resultHeld();
        done(true, held.isEmpty() ? tr("a statement of the user's runs in this worksheet") : held);
        return;
    }
    m_assistantDone = std::move(done);
    m_autoCommitted = false;
    m_autoCommitWaits = false;
    try
    {
        // DontSelectQueryEnum: the selection in the editor stays as it is
        query(statement, Normal, DontSelectQueryEnum);
    }
    catch (...)
    {
        if (m_assistantDone)
        {
            const auto failed = std::move(m_assistantDone);
            m_assistantDone = nullptr;
            failed(true, tr("the statement could not be started"));
        }
    }
}

namespace
{
    // What kind of statement a statement of a script is, for query(): by
    // its first word, and a PL/SQL block apart from code that creates a unit
    // A script is cut by the rules of the database's own client
    toScriptSplit::Dialect scriptDialect(const toConnection &connection)
    {
        if (connection.providerIs("QMYSQL"))
            return toScriptSplit::MySql;
        if (connection.providerIs("QPSQL"))
            return toScriptSplit::Postgres;
        return toScriptSplit::Oracle;
    }

    // Whether "auto commit" commits after the statement: one that changes
    // rows. A WITH changes rows when the statement after its queries writes,
    // or when one of its queries is itself a statement that writes
    // (PostgreSQL). Read by place, not by word: MERGE and its like are also
    // names of columns.
    // MySQL reads quotes and backslashes by the session's sql_mode; with
    // that unknown, a WITH counts as writing only if it does in every
    // reading, so that a doubt commits nothing.
    bool changesRows(const toSyntaxAnalyzer::statement &stat, const toConnection &connection, int textModes)
    {
        if (stat.statementType == toSyntaxAnalyzer::DML)
            return true;
        if (connection.providerIs("QPSQL"))
        {
            // DDL joins the transaction on PostgreSQL: committed as a change is
            const QStringList words = toSqlWrites::postgresWords(stat.sql);
            if (toPgStatement::definition(words) && !toPgStatement::outsideOnly(words))
                return true;
            return toSqlWrites::with(stat.sql, toSqlWrites::Postgres);
        }
        if (!connection.providerIs("QMYSQL"))
            return toSqlWrites::with(stat.sql, toSqlWrites::Oracle);
        if (textModes & toScriptSplit::ModesUnknown)
            return toSqlWrites::withInEveryMode(stat.sql);
        return toSqlWrites::with(stat.sql, toSqlWrites::MySql, 0, textModes & toScriptSplit::AnsiQuotes,
                                 textModes & toScriptSplit::NoBackslashEscapes);
    }

    void classifyStatement(toSyntaxAnalyzer::statement &stat, const toScriptSplit::Statement &each, toScriptSplit::Dialect dialect)
    {
        stat.sql = each.sql;
        const QString bare = toScriptSplit::bare(each.sql, dialect);
        stat.firstWord = bare.section(' ', 0, 0);
        static const QRegularExpression code("^CREATE (?:OR REPLACE )?(?:(?:NON)?EDITIONABLE )?(?:PACKAGE|PROCEDURE|FUNCTION|TRIGGER|TYPE|LIBRARY)\\b");
        if (each.sqlplus)
            stat.statementType = toSyntaxAnalyzer::SQLPLUS;
        else if (stat.firstWord == "SELECT" || stat.firstWord == "WITH")
            stat.statementType = toSyntaxAnalyzer::SELECT;
        else if (stat.firstWord == "INSERT" || stat.firstWord == "UPDATE" || stat.firstWord == "DELETE" || stat.firstWord == "MERGE")
            stat.statementType = toSyntaxAnalyzer::DML;
        else if (each.block && !code.match(bare).hasMatch())
            stat.statementType = toSyntaxAnalyzer::PLSQL;
        else if (stat.firstWord == "CREATE" || stat.firstWord == "ALTER" || stat.firstWord == "DROP" || stat.firstWord == "TRUNCATE"
                 || stat.firstWord == "RENAME" || stat.firstWord == "GRANT" || stat.firstWord == "REVOKE" || stat.firstWord == "COMMENT")
            stat.statementType = toSyntaxAnalyzer::DDL;
        else
            stat.statementType = toSyntaxAnalyzer::OTHER;
    }
}

// Split recalled SQL directly using SQL*Plus rules. The editor analyzer would
// read the same line numbers from the current buffer.
void toWorksheet::query(QString const& text, execTypeEnum execType)
{
    const toScriptSplit::Dialect dialect = scriptDialect(connection());
    const QList<toScriptSplit::Statement> statements = toScriptSplit::split(text, dialect, textModes());
    if (statements.isEmpty())
        return;
    if (statements.first().undecided)
    {
        Utils::toStatusMessage(modeUnread(), false, false);
        return;
    }
    if (const QString why = unended(statements, 0); !why.isEmpty())
    {
        Utils::toStatusMessage(why, false, false);
        return;
    }
    toSyntaxAnalyzer::statement stat;
    classifyStatement(stat, statements.first(), dialect);
    query(stat, execType, DontSelectQueryEnum);
}

void toWorksheet::query(toSyntaxAnalyzer::statement const& given, execTypeEnum execType, selectionModeEnum selectMode)
{
    if (Trace && Trace->blocksCommand())
        return;
    if (given.none)
    {
        Utils::toStatusMessage(given.refused ? (given.why.isEmpty() ? modeUnread() : given.why) : tr("Nothing to run at the cursor: only comments or blank lines"), false, false);
        return;
    }
    // an action waits for the statements of the text: one at a time (a
    // script under way goes on)
    if (execType != Direct && Editor->waitsForStatements())
        return;
    // its kind may be corrected below
    toSyntaxAnalyzer::statement statement = given;
    if (m_ofAssistant)
        statement.one = true;
    // nothing else runs in this worksheet while its script does: the session
    // is the script's (an action triggered by the assistant is no key or
    // click, and came through)
    if (m_scriptProgress && execType != Direct)
    {
        Utils::toStatusMessage(tr("Run Script is still running in this worksheet"));
        return;
    }
    if (sayHeld())
        return;
    Result->slotStop();
    RefreshTimer.stop();

    if (!statement.notInEditor && (!Editor->hasSelectedText() || selectMode))
        Editor->setSelection(statement.posFrom, statement.posTo);

    TLOG(0, toDecorator, __HERE__)
            << "Current statement: " << std::endl
            << statement.sql.toStdString() << std::endl;

    if (statement.firstWord.trimmed().isEmpty())
    {
        Utils::toStatusMessage(tr("Nothing to run at the cursor: only comments or blank lines"), false, false);
        return;
    }

    // Imitate something like "create or replace" syntax for MySQL
    //if (connection().providerIs("QMYSQL") && code && toConfigurationNewSingle::Instance().createAction() > 0)
    //mySQLBeforeCreate(chk);

    if (describe(statement))
        return;
    // (what the assistant runs is not the user's saying that a statement is whole)
    if (!m_ofAssistant && !m_assistantDone && execType != Direct)
    {
        RanAtRevision = TextRevision;
        RanSql = statement.sql;
    }

    QWidget *curr = ResultTab->currentWidget();
    Current->hide();
    Result->show();
    Current = Result;
    if (curr == Columns)
        ResultTab->setCurrentIndex(ResultTab->indexOf(Result));
    // a page that is not the one in front stays out of sight: shown, the
    // result grid lay over the page in front (over the plan, explained with
    // Messages in front after a script)
    if (ResultTab->indexOf(Result) >= 0 && ResultTab->currentWidget() != Result)
        Result->hide();

    const toSyntaxAnalyzer::statement asked = statement;
    // Substitution variables, Oracle only ("&" is an operator in MySQL and
    // PostgreSQL): the commands that steer them are carried out here, and
    // "&name" in anything else is replaced before the statement goes on
    if (connection().providerIs("Oracle")
            && toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::SubstitutionBool).toBool())
    {
        if (substitutionCommand(statement, execType))
            return;
        if (statement.statementType != toSyntaxAnalyzer::SQLPLUS && !substitute(statement, execType))
            return;
    }

    if (connection().providerIs("Oracle") && statement.firstWord.startsWith("EXEC", Qt::CaseInsensitive))
    {
        Utils::toStatusMessage("Ignoring SQL*Plus command", true);
        // todo handle leading spaces any comments here
        // put exec in anonymous plsql block or they won't work
        //m_lastQuery = m_lastQuery.sql.trimmed().right(m_lastQuery.sql.length() - m_lastQuery.firstWord.length())
        //m_lastQuery = QString("BEGIN\n%1;\nEND;").arg(m_lastQuery);
        return;
    }

    // the editor's lexer takes SET for a command of SQL*Plus on every
    // database: in MySQL and PostgreSQL it is SQL (wait_timeout, search_path).
    // Their own clients' commands are what the splitter knows
    if (statement.statementType == toSyntaxAnalyzer::SQLPLUS && !connection().providerIs("Oracle"))
    {
        const QList<toScriptSplit::Statement> split = toScriptSplit::splitUnrun(statement.sql, scriptDialect(connection()), textModes());
        if (!split.isEmpty() && !split.first().sqlplus)
            statement.statementType = toSyntaxAnalyzer::OTHER;
    }

    if (statement.statementType == toSyntaxAnalyzer::SQLPLUS)
    {
        QString t = connection().providerIs("QPSQL") ? tr("Ignoring psql command")
                    : connection().providerIs("QMYSQL") ? tr("Ignoring mysql client command") : tr("Ignoring SQL*Plus command");
        Time.start(); // nothing ran: its duration is none, not the time since the last statement
        {
            // a local command changes no rows: nothing of it is committed
            QScopedValueRollback<bool> ofScript(m_resultOfScript, true);
            slotFirstResult(statement.sql, toConnection::exception(t), false);
        }
        Utils::toStatusMessage(t, true);
        return ;
    }

    Time.start(); // Setup query duration timer
    m_FirstDataReceived = false;
    m_workSql = statement.sql;

    switch (execType)
    {
        case OnlyPlan:
            {
                // to the plan's tab without what a change of tab does there:
                // it explained the statement last executed, and the plan was
                // busy with that one when this statement's explain came
                if (ResultTab->currentIndex() != ResultTab->indexOf(Plan))
                {
                    const bool blocked = ResultTab->blockSignals(true);
                    ResultTab->setCurrentIndex(ResultTab->indexOf(Plan));
                    ResultTab->blockSignals(blocked);
                    CurrentTab = Plan;
                }
                Plan->query(statement.sql, toQueryParams() << statement.sql);
                slotUnhideResults();
            }
            break;
        case Parse:
            {
                try
                {
                    //parser connection().parse(QueryString);
                }
                catch (const QString &exc)
                {
                    addLog(exc);
                }
            }
            break;
            // This is in fact Batch Execution
        case Direct:
            {
                try
                {
                    // Keep scripts on the worksheet session. Returning it to the
                    // pool between statements would roll back changes and lose
                    // access to session state and temporary tables.
                    lockConnection();
                    if (!LockedConnection)
                        throw tr("The session of this worksheet could not be taken");
                    keepSession(statement.sql);
                    // "Save previous results" keeps the grids of single statements;
                    // a script's statements are run the same either way (its
                    // other branch was never ported and threw "TODO")
                    QString buffer;
                    if (m_scriptProgress)
                    {
                        // Run statements on a worker thread so the progress window
                        // stays responsive and Cancel can interrupt the server call.
                        const QSharedPointer<toConnectionSubLoan> loan = LockedConnection;
                        const QString sql = statement.sql;
                        const bool one = statement.one;
                        QString failure;
                        bool failed = false;
                        QString written;    // for Script Output
                        QThread *worker = QThread::create([&] {
                            try
                            {
                                toQuery query(*loan, sql, toQueryParams(), one);
                                bool end = query.eof();
                                const int columns = int(query.columns());
                                if (columns > 0)
                                {
                                    // a query: its rows as text, the first of them
                                    QStringList headings;
                                    for (const toCache::ColumnDescription &column : query.describe())
                                        headings << column.Name;
                                    while (headings.size() < columns)
                                        headings << QString();
                                    QList<QStringList> rows;
                                    QList<bool> numeric;
                                    for (int c = 0; c < columns; c++)
                                        numeric << true;
                                    while (!end && rows.size() < ScriptOutputRows)
                                    {
                                        QStringList row;
                                        for (int c = 0; c < columns; c++)
                                        {
                                            const toQValue value = query.readValue();
                                            if (!value.isNull() && !value.isNumber())
                                                numeric[c] = false;
                                            row << (value.isNull() ? QString() : value.displayData());
                                        }
                                        rows << row;
                                        end = query.eof();
                                    }
                                    written = toScriptOutput::table(headings, rows, numeric) + QLatin1Char('\n')
                                              + toScriptOutput::counted(rows.size(), !end);
                                    buffer = toScriptOutput::counted(rows.size(), !end);
                                }
                                else
                                    buffer = toRowsMessage(sql, query.rowsProcessed());
                                // what the server remarked on it, behind what it did
                                const toQueryRemarks remarks = query.remarks();
                                if (!remarks.isEmpty())
                                {
                                    if (!written.isEmpty())
                                        written = toWithRemarks(written, remarks);
                                    buffer = toWithRemarks(buffer.isEmpty() ? tr("Statement executed") : buffer, remarks);
                                }
                            }
                            catch (const QString &problem)
                            {
                                failure = problem;
                                failed = true;
                            }
                            catch (const std::exception &problem)
                            {
                                failure = QString::fromUtf8(problem.what());
                                failed = true;
                            }
                            catch (...)
                            {
                                failure = tr("The statement failed");
                                failed = true;
                            }
                        });
                        QEventLoop running;
                        connect(worker, &QThread::finished, &running, &QEventLoop::quit);
                        const QMetaObject::Connection stopping = connect(m_scriptProgress.data(), &QProgressDialog::canceled, this, [loan] {
                            try
                            {
                                (*loan)->cancel();
                            }
                            catch (...)
                            {
                            }
                        });
                        worker->start();
                        // Block worksheet input immediately to prevent edits or
                        // reentry. Delay the progress window and Cancel button for
                        // half a second.
                        if (!m_scriptProgress->isVisible())
                        {
                            QTimer::singleShot(500, &running, &QEventLoop::quit);
                            running.exec(QEventLoop::ExcludeUserInputEvents);
                            if (!worker->isFinished())
                                m_scriptProgress->show();
                        }
                        if (!worker->isFinished())
                            running.exec();
                        worker->wait();
                        delete worker;
                        disconnect(stopping);
                        if (failed)
                            throw failure;
                        // stopped, though the statement came back without an error
                        // (MySQL's SLEEP returns 1 when it is killed)
                        if (m_scriptProgress->wasCanceled())
                            buffer = tr("Cancelled.");
                        scriptSay(written.isEmpty() || m_scriptProgress->wasCanceled()
                                  ? (buffer.isEmpty() ? tr("Statement executed") : buffer) : written);
                    }
                    else
                    {
                        toQuery query(*LockedConnection, statement.sql, toQueryParams(), statement.one);
                        // a toQuery runs its statement on the first read: without
                        // one, a script's INSERT, UPDATE or DELETE never ran at all
                        query.eof();
                        buffer = toRowsMessage(statement.sql, query.rowsProcessed());
                        const toQueryRemarks remarks = query.remarks();
                        if (!remarks.isEmpty())
                            buffer = toWithRemarks(buffer.isEmpty() ? tr("Statement executed") : buffer, remarks);
                    }
                    if (buffer.isEmpty())
                        buffer = tr("Statement executed");

                    // this statement's own kind decides its commit, and a
                    // commit that fails is this statement's failure: the
                    // script does not go on as if it had worked
                    if (changesRows(statement, connection(), textModes()))
                    {
                        const QString refused = autoCommit();
                        if (!refused.isEmpty())
                        {
                            try
                            {
                                setNeedCommit(this->hasTransaction());
                            }
                            catch (...)
                            {
                            }
                            throw refused;
                        }
                    }
                    // the script's next statement runs in the schema this one left
                    followSession();
                    QScopedValueRollback<bool> ofScript(m_resultOfScript, true);
                    slotFirstResult(statement.sql, toConnection::exception(buffer), false);
                    showMessages();
                    // whether it left changes to commit, as after a statement run alone
                    assistantRan();
                }
                catch (const QString &exc)
                {
                    // the script's statement that failed, not the last one run alone
                    addLog(exc, statement.sql);
                    if (m_scriptProgress)
                        scriptSay(tr("Error at line %1:\n%2").arg(statement.lineFrom + 1).arg(toPasswordMask::mask(exc.trimmed())));
                    // the server closed the session: what the script did before is
                    // lost, so the rest is not run in a new one. The next run takes
                    // a new session
                    if (LockedConnection && (*LockedConnection)->isBroken())
                    {
                        unlockConnection();
                        Utils::toStatusMessage(exc);
                        throw BatchExecException();
                    }
                    // stopped by the Cancel of Run Script's window: the script ends there
                    if (m_scriptProgress && m_scriptProgress->wasCanceled())
                    {
                        Utils::toStatusMessage(tr("Run Script stopped"), false, false);
                        throw BatchExecException();
                    }
                    // Show and hide once to prevent Qt's timer from raising
                    // progress over the question. Stop a multi-statement
                    // selection on the first error.
                    if (m_scriptStopsAtError)
                        throw BatchExecException();
                    const bool progress = m_scriptProgress;
                    if (progress)
                    {
                        if (!m_scriptProgress->isVisible())
                            m_scriptProgress->show();
                        m_scriptProgress->hide();
                    }
                    // the buttons say what they do: an answer of "No" would run the rest
                    QMessageBox ask(QMessageBox::Question, tr("Direct Execute Error"),
                                    exc + "\n\n" + tr("Stop the script here, or continue with the next statement?"),
                                    QMessageBox::Yes | QMessageBox::No, this);
                    ask.button(QMessageBox::Yes)->setText(tr("Stop"));
                    ask.button(QMessageBox::No)->setText(tr("Continue"));
                    ask.setDefaultButton(QMessageBox::Yes);
                    ask.setEscapeButton(QMessageBox::Yes);
                    const bool stop = toQuestion::exec(&ask) != QMessageBox::No;
                    if (progress && !stop)
                    {
                        // the next statement runs with the screen frozen: the window
                        // is drawn first (it came back as a flash after a long statement)
                        m_scriptProgress->show();
                        QElapsedTimer drawn;
                        drawn.start();
                        while (drawn.elapsed() < 250
                               && !(m_scriptProgress->windowHandle() && m_scriptProgress->windowHandle()->isExposed()))
                            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 25);
                        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
                    }
                    if (stop)
                        throw BatchExecException();
                    if (!lockConnectionActClicked)
                        unlockConnection();
                }
            }
            break;
        case Normal:
            {
                //if (statement.statementType != toSyntaxAnalyzer::SELECT) TODO: check for "FOR UPDATE HERE
                {
                    lockConnection();
                    keepSession(statement.sql);
                    lockConnectionAct->setDisabled(true);
                }
                this->m_lastQuery = statement;
                m_lastAsked = asked;
                m_lastQueryAt = QDateTime::currentDateTime();

                // unhide the results pane if there's something to show
                if (m_lastQuery.statementType == toSyntaxAnalyzer::SELECT)
                {
                    ResultTab->setCurrentWidget(Result);
                    slotUnhideResults();
                }

                if (m_lastQuery.statementType == toSyntaxAnalyzer::PLSQL && outputAct->isChecked())
                {
                    ResultTab->setCurrentWidget(Output);
                    slotUnhideResults();
                }

                toQueryParams param;
                if (m_lastQuery.statementType == toSyntaxAnalyzer::SELECT || m_lastQuery.statementType == toSyntaxAnalyzer::DML)
                {
                    try
                    {
                        param = toParamGet::getParam(connection(), this, m_lastQuery.sql);
                    }
                    catch (...)
                    {
                        return ;
                    }
                }
                Utils::toStatusMessage(tr("Processing query"), true, false);

                stopAct->setEnabled(true);
                Poll.start(1000);
                Started->setToolTip(tr("Duration while query has been running\n\n") + statement.sql);
                stopAct->setEnabled(true);
                Result->setNumberColumn(toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::DisplayNumberColumnBool).toBool());


                try
                {
                    saveHistory();
                    Result->removeSQL();
                    Result->setOneStatement(m_lastQuery.one);
                    if (LockedConnection)
                        Result->querySub(LockedConnection, m_lastQuery.sql, param);
                    else
                        Result->query(m_lastQuery.sql, param);

                    if (CurrentTab)
                    {
                        // todo
                        // PV - let's open really required tab for called action
                        // e.g. Plan for explainplan, Result for run statement action etc.
                        // It stops to really run a statement when I expect explain plan
                        // if (CurrentTab == Plan)
                        // Plan->query(QueryString);
                        // else
                        if (CurrentTab == ResourceSplitter)
                            viewResources();
                    }
                }
                catch (const toConnection::exception &exc)
                {
                    addLog(exc);
                    if (!lockConnectionActClicked)
                        unlockConnection();
                }
                catch (const QString &exc)
                {
                    addLog(exc);
                    if (!lockConnectionActClicked)
                        unlockConnection();
                }
                Result->setSQLName(statement.sql.simplified().left(40));
            }
            break;
    }
}

toSubstitution::State toWorksheet::substitutionState() const
{
    toSubstitution::State state = m_substitution;
    if (!const_cast<toWorksheet*>(this)->connection().providerIs("Oracle")
            || !toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::SubstitutionBool).toBool())
        state.On = false;
    return state;
}

// Hide progress during questions. A brief show/hide prevents Qt's
// minimum-duration timer from raising it over the dialog. Return whether to
// restore it.
bool toWorksheet::scriptProgressAside()
{
    if (!m_scriptProgress)
        return false;
    if (!m_scriptProgress->isVisible())
        m_scriptProgress->show();
    m_scriptProgress->hide();
    return true;
}

bool toWorksheet::substitutionCommand(toSyntaxAnalyzer::statement const& statement, execTypeEnum execType)
{
    toSubstitution::Command command = toSubstitution::command(statement.sql, m_substitution);
    if (command.What == toSubstitution::Command::None)
        return false;
    if (command.What == toSubstitution::Command::Ask)
    {
        QString value;
        // the progress window of a script stays on top of a modal question: out of the way meanwhile
        const bool progress = scriptProgressAside();
        const bool answered = toSubstitutionAsk::accept(this, command, value);
        if (progress)
            m_scriptProgress->show();
        if (!answered)
        {
            Utils::toStatusMessage(tr("Aborted execution"), false, false);
            if (execType == Direct)
                throw BatchExecException();
            return true;
        }
        toSubstitution::accepted(command.Name, value, m_substitution);
        // a value typed hidden is not written into the log
        command.Message = command.Hide ? tr("Substitution variable %1 has its value").arg(command.Name)
                          : tr("Substitution variable %1 is \"%2\"").arg(command.Name, value);
    }
    Time.start(); // nothing ran on the database: its duration is none
    {
        // a local command changes no rows: nothing of it is committed
        QScopedValueRollback<bool> ofScript(m_resultOfScript, true);
        slotFirstResult(statement.sql, toConnection::exception(command.Message), false);
    }
    Utils::toStatusMessage(command.Message, false, false);
    return true;
}

bool toWorksheet::substitute(toSyntaxAnalyzer::statement &statement, execTypeEnum execType)
{
    const QList<toSubstitution::Wanted> wanted = toSubstitution::wanted(statement.sql, m_substitution);
    QMap<QString, QString> values;
    if (!wanted.isEmpty())
    {
        const bool progress = scriptProgressAside();
        const bool was = m_substitution.On;
        const bool answered = toSubstitutionAsk::values(this, wanted, m_substitution, values);
        if (progress)
            m_scriptProgress->show();
        if (answered && was && !m_substitution.On)
        {
            // said where SET DEFINE OFF says it: the Messages tab keeps it,
            // the status bar shows the statement's own result a moment later
            const QString said = tr("Substitution variables are off for this tab. SET DEFINE ON turns them on again.");
            // (only the line: the statement that waits has its own result to come)
            Time.start(); // nothing ran on the database: its duration is none
            addLog(said, QString("SET DEFINE OFF"));
            Utils::toStatusMessage(said, false, false);
        }
        if (!answered)
        {
            Utils::toStatusMessage(tr("Aborted execution"), false, false);
            // a script ends where its question was turned down
            if (execType == Direct)
                throw BatchExecException();
            return false;
        }
    }
    statement.sql = toSubstitution::apply(statement.sql, values, m_substitution);
    return true;
}

void toWorksheet::querySelection(execTypeEnum execType)
{
    // Run only the selected text, even on partial lines. Apply script splitting
    // to remove statement terminators.
    int lineFrom, indexFrom, lineTo, indexTo;
    Editor->getSelection(&lineFrom, &indexFrom, &lineTo, &indexTo);
    const toScriptSplit::Dialect dialect = scriptDialect(connection());
    const QList<toScriptSplit::Statement> statements = toScriptSplit::split(Editor->selectedText(), dialect, textModes());
    if (statements.isEmpty())
    {
        Utils::toStatusMessage(tr("Nothing to run in the selection: it holds only comments or blank lines"), false, false);
        return;
    }
    if (statements.first().undecided)
    {
        Utils::toStatusMessage(modeUnread(), false, false);
        return;
    }
    if (const QString why = unended(statements, lineFrom); !why.isEmpty())
    {
        Utils::toStatusMessage(why, false, false);
        return;
    }
    // several statements: each in its order, as a script, up to the first that fails
    if (statements.size() > 1 && execType == Normal)
    {
        if (!resultGivesWay())
        {
            if (!sayHeld())
                Utils::toStatusMessage(tr("A query of this worksheet is still running: stop it, or let it finish, before running the selection"));
            return;
        }
        if (m_scriptProgress)
        {
            Utils::toStatusMessage(tr("Run Script is still running in this worksheet"));
            return;
        }
        runScript(Editor->selectedText(), lineFrom, true);
        return;
    }
    toSyntaxAnalyzer::statement stat;
    classifyStatement(stat, statements.first(), dialect);
    // where an error of the database is shown
    stat.lineFrom = lineFrom + statements.first().firstLine - 1;
    stat.lineTo = lineFrom + statements.first().lastLine - 1;
    query(stat, execType, DontSelectQueryEnum);
}


void toWorksheet::saveHistory(void)
{
}

QString toWorksheet::duration(int dur, bool hundreds)
{
    char buf[100];
    if (dur >= 3600000)
    {
        if (hundreds)
            sprintf(buf, "%d:%02d:%02d.%02d", dur / 3600000, (dur / 60000) % 60, (dur / 1000) % 60, (dur / 10) % 100);
        else
            sprintf(buf, "%d:%02d:%02d", dur / 3600000, (dur / 60000) % 60, (dur / 1000) % 60);
    }
    else
    {
        if (hundreds)
            sprintf(buf, "%d:%02d.%02d", dur / 60000, (dur / 1000) % 60, (dur / 10) % 100);
        else
            sprintf(buf, "%d:%02d", dur / 60000, (dur / 1000) % 60);
    }
    return QString::fromLatin1(buf);
}

// The commit after a statement that changed rows, with "auto commit" on.
// Returns why it failed; empty when it worked or none was due.
QString toWorksheet::autoCommit()
{
    if (!LockedConnection || !toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool).toBool())
        return QString();
    QString refused;
    try
    {
        if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_AUTO_COMMIT_FAILS"))
        {
            // the test's refusal: the first commit only, or every one
            const bool once = qgetenv("TORA_TEST_AUTO_COMMIT_FAILS") == "once";
            if (once)
                qunsetenv("TORA_TEST_AUTO_COMMIT_FAILS");
            if (once)
                (*LockedConnection)->rollback();
            throw QString("the commit was made to fail by the test");
        }
        (*LockedConnection)->commit();
        m_autoCommitted = true;
    }
    catch (const QString &said)
    {
        refused = said.trimmed().isEmpty() ? tr("no reason was given") : said.trimmed();
    }
    if (refused.isEmpty())
        return QString();
    return tr("The statement ran, and the commit after it (auto commit) failed: %1\n"
              "Look at the data before you run the statement again.").arg(refused);
}

void toWorksheet::slotFirstResult(const QString &sql,
                                  const toConnection::exception &result,
                                  bool error)
{
    // Stop ticking clock
    // TODO: resume (un-pause) the clock when read-all is executed in Model
    Poll.stop();

    m_FirstDataReceived = true;
    m_fetchLogItem = nullptr;

    // With "auto commit" the commit is part of what the statement comes to:
    // it runs before anybody is told that the statement worked, and a
    // commit that fails is the statement's result.
    // (m_lastQuery is the statement run by Execute; a statement of a script
    // or a local command reports here too, and has seen to its own commit)
    // (a statement whose rows are still being read holds its session: the
    // commit waits for the end of the reading)
    const toEventQuery::Fetch fetch = Result->fetchState();
    if (!error && !m_resultOfScript && changesRows(m_lastQuery, connection(), textModes())
            && (fetch == toEventQuery::Fetch::Reading || fetch == toEventQuery::Fetch::Paused
                || fetch == toEventQuery::Fetch::Skipping))
    {
        m_autoCommitWaits = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool).toBool();
        m_fetchChanges = true;
        Result->setFetchMayWrite();
        setNeedCommit(true);
    }
    else if (!error && !m_resultOfScript && changesRows(m_lastQuery, connection(), textModes()))
    {
        const QString refused = autoCommit();
        if (!refused.isEmpty())
        {
            slotFirstResult(sql, toConnection::exception(refused), true);
            try
            {
                setNeedCommit(this->hasTransaction());
            }
            catch (...)
            {
            }
            return;
        }
    }

    // A statement whose rows are still read: its Messages row and the status
    // line follow it (followFetch). One that changes rows has no count yet.
    const bool reading = !error && !m_resultOfScript && sql == m_lastQuery.sql
                         && (fetch == toEventQuery::Fetch::Reading || fetch == toEventQuery::Fetch::Paused
                             || fetch == toEventQuery::Fetch::Skipping);
    QString pending;
    if (reading)
    {
        m_fetchSql = sql;
        if (m_fetchChanges)
            pending = fetchWords();
    }

    // the query that ended a script: what the grid got of it, or its error,
    // is the last piece of the script's output
    // the query that ended a script: what it gave is in Script Output
    const bool endedScript = m_scriptTail;
    if (m_scriptTail)
    {
        m_scriptTail = false;
        if (error)
            scriptSay(tr("Error at line %1:\n%2").arg(m_scriptTailLine + 1).arg(toPasswordMask::mask(((QString) result).trimmed())));
        else
            QTimer::singleShot(0, this, &toWorksheet::scriptSayGrid);
    }

    if (m_assistantDone)
    {
        const auto tell = std::move(m_assistantDone);
        m_assistantDone = nullptr;
        // What it left open holds locks until the user commits or rolls
        // back: show that, for a PL/SQL block as for an UPDATE.
        if (!error)
        {
            try
            {
                setNeedCommit(this->hasTransaction());
            }
            catch (...)
            {
            }
        }
        tell(error, (QString) result);
    }
    // for "Ask the assistant about the last error"
    if (error)
    {
        m_failedSql = sql;
        m_failedWith = (QString) result;
    }
    askErrorAct->setEnabled(!m_failedWith.isEmpty());

    if (error && result.offset() >= 0 && toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::MoveToErrorBool).toBool())
        Editor->setCursorPosition(m_lastQuery.lineFrom + result.line() - 1, result.column() - 1);

    if (error && LockedConnection && (*LockedConnection)->isBroken())
        unlockConnection();

    // What was sent beside the statement at the cursor, when that may be why
    // it failed: said on the error's first line, which is what the status
    // line and Messages show
    QString hint;
    if (error && !m_resultOfScript && m_lastQuery.unclosedTo > 0)
        hint = tr("No line holding only / follows this block; the text to line %1 was sent with it.").arg(m_lastQuery.unclosedTo);
    else if (error && !m_resultOfScript && m_lastQuery.blankInside > 0)
        hint = tr("Lines %1 to %2 were sent as one statement, across the blank line %3: end each statement with ; "
                  "or choose \"Blank lines can end a statement\" in Preferences, Editor Settings.")
                   .arg(m_lastQuery.lineFrom + 1).arg(m_lastQuery.lineTo + 1).arg(m_lastQuery.blankInside);
    QString told = QString(result).trimmed();
    if (!hint.isEmpty())
    {
        const qsizetype lineEnd = told.indexOf(QLatin1Char('\n'));
        told.insert(lineEnd < 0 ? told.size() : lineEnd, QStringLiteral("  ") + hint);
    }

    if (error)
    {
        // the error, where the statements and their results are listed
        if (ResultTab && Logging)
        {
            slotUnhideResults();
            ResultTab->setCurrentWidget(endedScript && ScriptOutput ? static_cast<QWidget*>(ScriptOutput) : static_cast<QWidget*>(Logging));
        }
        // (what it did to the transaction is on a line of its own in the text)
        const QString ended = toConnection::exception::endedText(result.transaction());
        Utils::toStatusMessage(told.section('\n', 0, 0) + (ended.isEmpty() ? QString() : QStringLiteral("  ") + ended), false, false);
        // and nothing waits for a commit that the server no longer holds
        if (result.transaction() != toConnection::exception::NotSaid)
        {
            try
            {
                setNeedCommit(this->hasTransaction());
            }
            catch (...)
            {
            }
        }
    }

    if (!error)
    {
        if (ResultTab)
            slotChangeResult(ResultTab->indexOf(CurrentTab));

        // A statement without rows to show says what it did, in front;
        // a block run with output on shows the output instead
        // (a statement that returns rows, as INSERT ... RETURNING, shows them)
        const bool rows = Result->model() && Result->model()->columnCount() > 1;
        if (rows && !m_resultOfScript && !endedScript && sql == m_lastQuery.sql)
        {
            ResultTab->setCurrentWidget(Result);
            slotUnhideResults();
        }
        else if (m_lastQuery.statementType != toSyntaxAnalyzer::SELECT
                 && !(m_lastQuery.statementType == toSyntaxAnalyzer::PLSQL && outputAct->isChecked()))
            showMessages();

        try
        {
            // TODO: DDL commit/rollback on non-Oracle DBs
            // TODO: move this into queryDone
            // (with auto commit the commit has run above: nothing waits)
            if (m_lastQuery.statementType == toSyntaxAnalyzer::DML)
                setNeedCommit(this->hasTransaction());
        }
        TOCATCH;

        QString str = pending.isEmpty() ? QString(result) : pending;
        str += "\n" + tr("(Duration ") + duration(Time.elapsed()) + ")";
        if (sql == m_lastQuery.sql)
            Result->setDuration(duration(Time.elapsed()));
        Utils::toStatusMessage(str, false, false);
    }

    addLog(!hint.isEmpty() ? told : !pending.isEmpty() ? pending : QString(result), sql);
    m_resultLogItem = !error && sql == m_lastQuery.sql ? LastLogItem : nullptr;
    if (reading)
    {
        m_fetchLogItem = LastLogItem;
        // the fetch may have gone on meanwhile (paused, over): its row and the
        // status line were not there to be told when it did
        followFetch();
    }

    saveDefaults();
}

QString toWorksheet::fetchWords() const
{
    const QString verb = toRowsVerb(m_fetchSql);
    const QString what = verb.isEmpty() ? tr("Statement") : verb;
    switch (Result->fetchState())
    {
        case toEventQuery::Fetch::Reading:
            return tr("%1 running · Rows still being read").arg(what);
        case toEventQuery::Fetch::Paused:
            return tr("%1 paused · Awaiting your choice").arg(what);
        case toEventQuery::Fetch::Skipping:
            return tr("%1 running · Skipping the remaining rows").arg(what);
        default:
            return QString();
    }
}

void toWorksheet::followFetch()
{
    // the row may be gone with the log cleared or trimmed
    if (m_fetchLogItem && (!Logging || Logging->indexOfTopLevelItem(m_fetchLogItem) < 0))
        m_fetchLogItem = nullptr;
    toResultModel *model = Result->model();
    if (!m_fetchLogItem || !model)
        return;
    const toResultModel::FetchInfo &fetch = model->fetchInfo();
    const bool changes = m_fetchChanges || fetch.mayWrite;
    QString text;
    bool over = false;
    switch (fetch.state)
    {
        case toEventQuery::Fetch::Reading:
        case toEventQuery::Fetch::Paused:
        case toEventQuery::Fetch::Skipping:
            if (changes)
                text = fetchWords();
            break;
        case toEventQuery::Fetch::Complete:
        case toEventQuery::Fetch::Partial:
            over = true;
            if (changes)
            {
                // the count is the statement's own, told with its end
                if (fetch.processed >= 0)
                    text = toRowsMessage(m_fetchSql, fetch.processed);
                if (text.isEmpty())
                {
                    const QString verb = toRowsVerb(m_fetchSql);
                    text = tr("%1 completed.").arg(verb.isEmpty() ? tr("Statement") : verb);
                }
                if (fetch.state == toEventQuery::Fetch::Partial)
                    text += QLatin1Char(' ') + tr("Result incomplete: %1 read and not kept.").arg(Utils::toRows(fetch.skipped));
                text = toWithRemarks(text, model->remarks());
            }
            break;
        case toEventQuery::Fetch::Stopped:
        case toEventQuery::Fetch::Failed:
            over = true;
            text = model->fetchSummary();
            break;
        case toEventQuery::Fetch::None:
            return;
    }
    if (!text.isEmpty())
    {
        m_fetchLogItem->setText(1, text);
        // a statement that waits for the user's choice says so until then
        const bool waits = fetch.state == toEventQuery::Fetch::Paused || fetch.state == toEventQuery::Fetch::Skipping;
        Utils::toStatusMessage(text, waits, false);
        m_fetchSaid = text;
        // Another message may take the line and leave it empty when its time
        // is up: the wait is told again then, while this tab is in front.
        if (waits && !m_waitsSaid)
        {
            m_waitsSaid = new QTimer(this);
            m_waitsSaid->setInterval(1500);
            connect(m_waitsSaid, &QTimer::timeout, this, [this]()
            {
                toResultModel *now = Result ? Result->model() : nullptr;
                const toEventQuery::Fetch state = now ? now->fetchInfo().state : toEventQuery::Fetch::None;
                if (state != toEventQuery::Fetch::Paused && state != toEventQuery::Fetch::Skipping)
                {
                    m_waitsSaid->stop();
                    return;
                }
                QMainWindow *window = qobject_cast<QMainWindow*>(this->window());
                // (or still holds what this tab said before the wait began)
                const QString line = window ? window->statusBar()->currentMessage() : QString();
                const QString words = fetchWords();
                if (window && toWorkSpaceSingle::Instance().currentTool() == this && line != words
                        && (line.isEmpty() || line == m_fetchSaid))
                {
                    Utils::toStatusMessage(words, true, false);
                    m_fetchSaid = words;
                }
            });
        }
        if (waits)
            m_waitsSaid->start();
    }
    if (over)
        m_fetchLogItem = nullptr;
}

void toWorksheet::slotLastResult(const QString &message, bool error)
{
    Utils::toStatusMessage(message, false, false);
}

void toWorksheet::slotUnhideResults(const QString &,
                                    const toConnection::exception &,
                                    bool error)
{
    if (!error && Result->model()->rowCount() > 0)
        slotUnhideResults();
}

void toWorksheet::slotUnhideResults()
{
    // move splitter if currently hidden
    if (EditSplitter->sizes()[1] == 0)
        EditSplitter->setSizes(EditSplitterSizes);
}

void toWorksheet::showMessages()
{
    if (!ResultTab || !Logging)
        return;
    slotUnhideResults();
    ResultTab->setCurrentWidget(Logging);
}

void toWorksheet::slotResultsPane(bool show)
{
    const QList<int> sizes = EditSplitter->sizes();
    if (show)
        slotUnhideResults();
    else if (sizes[1] > 0)
    {
        // kept, to come back at the same size
        EditSplitterSizes = sizes;
        EditSplitter->setSizes({ sizes[0] + sizes[1], 0 });
    }
}

QList<QAction*> toWorksheet::viewActions()
{
    resultsPaneAct->setChecked(EditSplitter->sizes()[1] > 0);
    return { resultsPaneAct };
}

// An action on the statement at the cursor, run when the statements of the
// text are known and only where it was asked: the same connection and
// schema, neither changed meanwhile. A second one while one waits does nothing.
namespace
{
    QAtomicInt AtCursorRun;
}

int toWorksheet::atCursorRun()
{
    return AtCursorRun.loadAcquire();
}

void toWorksheet::atCursor(std::function<void()> then)
{
    const int target = m_target;
    const bool ofAssistant = m_ofAssistant;
    Editor->whenStatementsKnown([this, target, ofAssistant, then]()
    {
        if (target != m_target)
            return;
        AtCursorRun.ref();
        const OfAssistant whose(this, ofAssistant);
        then();
    });
}

void toWorksheet::dropPending()
{
    ++m_target;
    // (the schema is set while the worksheet is being made)
    if (Editor && Editor->dropWaiting())
        Utils::toStatusMessage(tr("The connection, the schema or the window has changed: nothing was run"), false, false);
}

void toWorksheet::slotExecute()
{
    if (Trace && Trace->blocksCommand())
        return;
    if (Editor->waitsForStatements())
        return;
    if (Editor->hasSelectedText())
    {
        querySelection(Normal);
        return;
    }
    atCursor([this]()
    {
        toSyntaxAnalyzer::statement stat = Editor->currentStatement();
        query(stat, Normal);
    });
}

void toWorksheet::updateDebugAct()
{
    if (!debugAct)
        return;
    bool oracle = false;
    try
    {
        oracle = connection().providerIs("Oracle");
    }
    catch (...)
    {
    }
    debugAct->setVisible(oracle && toDebugger::enabled());
    if (!debugAct->isVisible())
        return;
    if (Editor->hasSelectedText())
    {
        // judged as Debug will judge it: F9 leaves the statement it ran selected
        const toDebugBlockText selected = toDebugPrepareBlock(Editor->selectedText());
        debugAct->setEnabled(selected.error.isEmpty());
        debugAct->setToolTip(selected.error.isEmpty() ? tr("Debug the selected PL/SQL block or CALL in the PL/SQL Debugger (F11)")
                                                      : tr("Debug (F11): %1").arg(selected.error));
        return;
    }
    if (!Editor->statementsKnown())
    {
        // asked again when the statements are known: until then it stays as it was
        m_debugCheck.start(300);
        return;
    }
    const toSyntaxAnalyzer::statement stat = Editor->currentStatement();
    static const QStringList starts{"DECLARE", "BEGIN", "CALL", "EXEC", "EXECUTE"};
    const bool block = !stat.none && starts.contains(stat.firstWord.toUpper());
    debugAct->setEnabled(block);
    debugAct->setToolTip(block ? tr("Debug the PL/SQL block at the cursor in the PL/SQL Debugger (F11): it halts on entry to the stored routines it calls")
                               : stat.none ? tr("Debug runs a PL/SQL block (DECLARE, BEGIN), EXEC or CALL: there is no statement at the cursor")
                                           : tr("Debug runs a PL/SQL block (DECLARE, BEGIN), EXEC or CALL: the statement at the cursor is not one"));
}

bool toWorksheet::actionsSettled() const
{
    return !m_debugCheck.isActive() && (Editor->hasSelectedText() || Editor->statementsKnown());
}

void toWorksheet::slotDebug()
{
    if (!debugAct || !debugAct->isVisible() || Editor->waitsForStatements())
        return;
    if (Editor->hasSelectedText())
    {
        debugText(Editor->selectedText());
        return;
    }
    atCursor([this]()
    {
        const toSyntaxAnalyzer::statement stat = Editor->currentStatement();
        if (stat.none)
        {
            Utils::toStatusMessage(tr("There is no PL/SQL block at the cursor to debug"), false, false);
            return;
        }
        debugText(stat.sql);
    });
}

void toWorksheet::debugText(const QString &text)
{
    // Substitution as F9 does it, then one statement, a block or a CALL
    toSyntaxAnalyzer::statement statement;
    statement.sql = text;
    if (!substitute(statement, Normal))
        return;
    const toDebugBlockText block = toDebugPrepareBlock(statement.sql);
    if (!block.error.isEmpty())
    {
        Utils::toStatusMessage(block.error, false, false);
        return;
    }
    QStringList names;
    QString why;
    const QString bound = toDebugBindForm(block.text, &names, &why);
    if (!why.isEmpty())
    {
        Utils::toStatusMessage(why, false, false);
        return;
    }
    QMap<QString, QString> values;
    if (!toParamGet::getValues(this, names, &values))
    {
        Utils::toStatusMessage(tr("Aborted execution"), false, false);
        return;
    }
    // The debugger runs in a session of its own
    if (hasTransaction())
    {
        QMessageBox question(QMessageBox::Warning, tr("Debug"),
                             tr("This tab holds changes that are not committed. The debug run uses a session of its own: the block will not see them."),
                             QMessageBox::NoButton, this);
        question.setObjectName(QStringLiteral("worksheetDebugUncommitted"));
        QPushButton *anyway = question.addButton(tr("Debug Anyway"), QMessageBox::AcceptRole);
        question.addButton(QMessageBox::Cancel);
        question.setDefaultButton(QMessageBox::Cancel);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        question.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
        toQuestion::exec(&question);
        if (question.clickedButton() != anyway)
            return;
    }
    toDebugger *debugger = toDebugger::of(connection());
    if (!debugger)
        return;
    toDebugCall call;
    call.text = bound;
    call.source = block.text;
    call.values = values;
    call.schema = schema();
    toWorkSpaceSingle::Instance().setCurrentTool(debugger);
    if (!debugger->debugBlock(call))
        Utils::toStatusMessage(tr("The PL/SQL Debugger is preparing or running another run: the block was not run."), false, false);
}

void toWorksheet::slotExplainPlan()
{
    if (Trace && Trace->blocksCommand())
        return;
    if (Editor->waitsForStatements())
        return;
    // Explain a single selected statement directly. For multiple statements,
    // explain only the one at the cursor.
    if (Editor->hasSelectedText() && toScriptSplit::splitUnrun(Editor->selectedText(), scriptDialect(connection()), textModes()).size() == 1)
    {
        querySelection(OnlyPlan);
        return ;
    }
    atCursor([this]()
    {
        toSyntaxAnalyzer::statement stat = Editor->currentStatement();
        query(stat, OnlyPlan);
    });
}

// Step through statements: the one at the cursor, and then the cursor goes
// to the next, so that the step after runs that one (it ran the same again)
void toWorksheet::slotExecuteStep()
{
    if (Trace && Trace->blocksCommand())
        return;
    atCursor([this]() { executeStep(); });
}

void toWorksheet::executeStep()
{
    toSyntaxAnalyzer::statement stat = Editor->currentStatement();
    query(stat, Normal);
    if (stat.none)
        return;
    // On to the next statement, on the same line or below; one that will be
    // refused is stopped at, to be said at the next step
    int line = 0, column = 0;
    if (Editor->analyzer()->knowsNext())
    {
        if (!Editor->analyzer()->statementAfter(stat, line, column))
            return;
        Editor->setCursorPosition(line, column);
        Editor->ensureLineVisible(line);
        return;
    }
    for (line = stat.lineTo + 1; line < Editor->lines(); ++line)
        if (!Editor->text(line).trimmed().isEmpty())
        {
            Editor->setCursorPosition(line, 0);
            Editor->ensureLineVisible(line);
            break;
        }
}

void toWorksheet::slotToggleStatistic(void)
{
    statisticAct->toggle();
}


// Release the worksheet session for the script by ending an idle fetch. Keep
// displayed rows and leave active statements alone.
QString toWorksheet::unended(const QList<toScriptSplit::Statement> &statements, int firstLine)
{
    for (const toScriptSplit::Statement &each : statements)
    {
        if (each.unitBelow)
            return each.delimiterBelow ? toSyntaxAnalyzer::unendedAboveDelimiter(firstLine + each.firstLine, firstLine + each.unitBelow)
                                       : toSyntaxAnalyzer::unendedAbove(firstLine + each.firstLine, firstLine + each.unitBelow);
        if (each.bodyUnknown)
            return toSyntaxAnalyzer::routineUnended(firstLine + each.firstLine);
        // MySQL: where the rest ends depends on a mode set while the script
        // runs; any way it may be read counts, so that nothing of it runs
        if (each.undecided)
        {
            const toScriptSplit::Unended found = toScriptSplit::unendedInAnyReading(each);
            if (found.routine)
                return toSyntaxAnalyzer::routineUnended(firstLine + found.routine);
            if (found.unit)
                return found.delimiter ? toSyntaxAnalyzer::unendedAboveDelimiter(firstLine + found.line, firstLine + found.unit)
                                       : toSyntaxAnalyzer::unendedAbove(firstLine + found.line, firstLine + found.unit);
            if (!found.checked)
                return tr("Not run: the script changes sql_mode so often that where its statements end could not be read "
                          "ahead for every way it may be set. Run it in parts.");
        }
    }
    return QString();
}

QString toWorksheet::modeUnread()
{
    return toSyntaxAnalyzer::modeUnread();
}

int toWorksheet::textModes() const
{
    try
    {
        if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_TEXT_MODES_UNKNOWN"))
            return toScriptSplit::ModesUnknown;
        if (LockedConnection)
            return (*LockedConnection)->textModes();
        return connection().textModes();
    }
    catch (...)
    {
        return 0;
    }
}

bool toWorksheet::sessionCommits() const
{
    try
    {
        return LockedConnection && (*LockedConnection)->commitsEachStatement();
    }
    catch (...)
    {
        return false;
    }
}

QString toWorksheet::resultHeld() const
{
    switch (Result->fetchState())
    {
        case toEventQuery::Fetch::Paused:
            return tr("The last statement waits for your choice on the line under its rows; nothing else runs in this "
                      "worksheet until then");
        case toEventQuery::Fetch::Skipping:
            return tr("The rows of the last statement are being read and not kept; Stop pauses that. Nothing else runs in "
                      "this worksheet until it ends");
        case toEventQuery::Fetch::Reading:
            // a query that only reads gives way to the next statement; one
            // that changes rows is not undone by it unasked
            if (m_fetchChanges)
                return tr("The last statement changes data and its rows are still being read; nothing else runs in this "
                          "worksheet until it ends. Stop cancels it and undoes what it changed");
            return QString();
        default:
            return QString();
    }
}

bool toWorksheet::sayHeld() const
{
    const QString held = resultHeld();
    if (held.isEmpty())
        return false;
    Utils::toStatusMessage(held, false, false);
    return true;
}

bool toWorksheet::resultGivesWay()
{
    // a statement that may have written is never canceled without a choice
    if (!resultHeld().isEmpty())
        return false;
    if (!Result->running())
        return true;
    if (!m_FirstDataReceived)
        return false;
    Result->slotStop();
    return true;
}

// Run Script uses the worksheet session and SQL*Plus boundaries. A package body
// can contain blank lines and ends at a standalone slash. Execute at Cursor uses
// blank lines instead.
void toWorksheet::slotExecuteAll()
{
    if (Trace && Trace->blocksCommand())
        return;
    if (Editor->waitsForStatements())
        return;
    // the script runs in the worksheet's session, which a query still
    // fetching its rows is using
    if (!resultGivesWay())
    {
        if (!sayHeld())
            Utils::toStatusMessage(tr("A query of this worksheet is still running: stop it, or let it finish, before running the script"));
        return;
    }
    // the window takes input between statements: Run Script again meanwhile
    // ran the script a second time, interleaved with the first
    if (m_scriptProgress)
    {
        Utils::toStatusMessage(tr("Run Script is still running in this worksheet"));
        return;
    }
    runScript(Editor->text(), 0, false);
}

// Return the number of statements run in the worksheet session. For a selection,
// firstLine is its editor offset and the first error stops execution without
// prompting.
int toWorksheet::runScript(const QString &text, int firstLine, bool selection)
{
    if (Trace && Trace->blocksCommand())
        return 0;
    const toScriptSplit::Dialect dialect = scriptDialect(connection());
    QList<toScriptSplit::Statement> statements = toScriptSplit::split(text, dialect, textModes());
    // nothing of a script runs where the user has not said where a statement ends
    if (const QString why = unended(statements, firstLine); !why.isEmpty())
    {
        ScriptOutput->clear();
        scriptSay(why);
        Utils::toStatusMessage(why, false, false);
        return 0;
    }

    // all of them, from the top, as the action says and Toad's F5 does
    int cline = 0, lastLinePos = 0, ran = 0;
    bool failed = false, unread = false;
    QString stoppedWhy;
    m_scriptStopsAtError = selection;

    QProgressDialog dialog(tr("Executing all statements"),
                           tr("Cancel"),
                           0,
                           Editor->lines(),
                           this);
    dialog.setWindowTitle(tr("Run Script"));
    // Reserve the worksheet session while the script runs. Keep input limited to
    // the progress window and Assistant so the user can still ask questions.
    dialog.setWindowModality(Qt::NonModal);
    const toQuestion::Hold undisturbed(&dialog);
    dialog.setMinimumWidth(480);
    dialog.setSizeGripEnabled(true);
    dialog.setAutoClose(false);
    dialog.setAutoReset(false);
    int number = 0;
    // Route the final query through Execute exactly once so its rows appear in
    // the grid.
    toSyntaxAnalyzer::statement tail;
    bool haveTail = false;
    ScriptOutput->clear();
    // the question after a failed statement is asked with this out of the way
    m_scriptProgress = &dialog;
    const auto forget = qScopeGuard([this] { m_scriptProgress = nullptr; m_scriptStopsAtError = false; });
    for (qsizetype at = 0; at < statements.size(); ++at)
    {
        if (statements.at(at).undecided)
        {
            // MySQL: a statement that has run now left sql_mode at something
            // that could not be read ahead. The rest is cut as the session
            // reads it from here on.
            const toScriptSplit::Statement rest = statements.at(at);
            const int modes = textModes();
            if (modes & toScriptSplit::ModesUnknown)
            {
                unread = true;
                scriptSay(tr("Stopped before line %1: the session's sql_mode could not be read, and where the statements from "
                             "there on end depends on the mode. Nothing from line %1 on was run.")
                          .arg(firstLine + rest.firstLine));
                break;
            }
            const QList<toScriptSplit::Statement> resolved = toScriptSplit::splitRest(rest, dialect, modes);
            // checked before the script began; this holds where the mode
            // changed too often to read every way ahead
            if (const QString why = unended(resolved, firstLine); !why.isEmpty())
            {
                unread = true;
                stoppedWhy = why;
                scriptSay(tr("Stopped before line %1, after %n statement(s) had run. %2", nullptr, ran)
                          .arg(firstLine + rest.firstLine).arg(why));
                break;
            }
            statements = statements.mid(0, at) + resolved;
            --at;
            continue;
        }
        const toScriptSplit::Statement each = statements.at(at);
        // the editor counts its lines from 0
        const int lineFrom = firstLine + each.firstLine - 1, lineTo = firstLine + each.lastLine - 1;
        // which statement runs, by its number and its start
        QString start = each.sql.simplified();
        if (start.size() > 70)
            start = start.left(70) + QString::fromUtf8("\xe2\x80\xa6");
        dialog.setLabelText(tr("Statement %1 of %2, line %3:\n%4").arg(++number).arg(statements.size()).arg(lineFrom + 1).arg(toPasswordMask::mask(start)));
        dialog.setValue(lineFrom);
        // keys and clicks only once the window is up, which then takes them
        qApp->processEvents(dialog.isVisible() ? QEventLoop::AllEvents : QEventLoop::ExcludeUserInputEvents);
        if (dialog.wasCanceled())
            break;

        if (lineTo < cline)
            continue;

        toSyntaxAnalyzer::statement stat(lineFrom, lineTo);
        stat.sql = each.sql;
        stat.posFrom = Editor->SendScintilla(QsciScintilla::SCI_POSITIONFROMLINE, lineFrom);
        stat.posTo = Editor->SendScintilla(QsciScintilla::SCI_GETLINEENDPOSITION, lineTo);
        classifyStatement(stat, each, dialect);

        if (number == statements.size() && stat.statementType == toSyntaxAnalyzer::SELECT)
        {
            tail = stat;
            haveTail = true;
            lastLinePos = lineTo;
            break;
        }

        // the last one that ran is the one to run again, not the one from before the script
        if (stat.statementType != toSyntaxAnalyzer::SQLPLUS)
            m_lastAsked = stat;
        try
        {
            query(stat, Direct, DontSelectQueryEnum);
        }
        catch ( BatchExecException const& e)
        {
            Q_UNUSED(e);
            failed = true;
            break;
        }
        ++ran;

        if (Current)
            if (toResultView *last = dynamic_cast<toResultView *>(Current))
                if (toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::ExecLogBool).toBool())
                    if (last->firstChild())
                        History[LastID] = last;
        lastLinePos = lineTo;
    }

    if (haveTail && !dialog.wasCanceled())
    {
        // the progress window is done with; the query is the worksheet's own now
        dialog.reset();
        dialog.hide();
        m_scriptProgress = nullptr;
        if (!selection)
            Editor->setSelection(cline, 0, lastLinePos+1, 0);
        // what the grid gets of it goes to Script Output as well, once
        m_scriptTail = true;
        m_scriptTailLine = tail.lineFrom;
        query(tail, Normal, DontSelectQueryEnum);
        ResultTab->setCurrentWidget(ScriptOutput);
        return ran + 1;
    }

    if (ran > 0 || failed || unread)
        ResultTab->setCurrentWidget(ScriptOutput);
    if (unread && !stoppedWhy.isEmpty())
        Utils::toStatusMessage(tr("The script stopped after %1 statements: %2 See Script Output.").arg(ran).arg(stoppedWhy), false, false);
    else if (unread)
        Utils::toStatusMessage(tr("The script stopped after %1 statements: sql_mode was changed and could not be read. See Script Output.").arg(ran), false, false);
    if (!selection)
        Editor->setSelection(cline, 0, lastLinePos+1, 0);
    else if (unread)
        ;
    else if (failed)
        Utils::toStatusMessage(tr("%1 of the %2 selected statements ran; statement %3 failed and the rest did not run. Its error is in Messages.")
                               .arg(ran).arg(statements.size()).arg(ran + 1), false, false);
    else if (ran < statements.size())
        Utils::toStatusMessage(tr("%1 of the %2 selected statements ran; stopped.").arg(ran).arg(statements.size()), false, false);
    else
        Utils::toStatusMessage(tr("All %1 selected statements ran.").arg(ran), false, false);
    return ran;
}

// Checks the statement at the cursor on the server without running it, and
// says what it found: it said nothing, so that a statement without an error
// and one that was not checked at all looked the same.
void toWorksheet::slotParse()
{
    if (Trace && Trace->blocksCommand())
        return;
    atCursor([this]() { parseAtCursor(); });
}

void toWorksheet::parseAtCursor()
{
    Utils::toBusy busy;
    toSyntaxAnalyzer::statement stat = Editor->currentStatement();
    if (stat.none)
    {
        Utils::toStatusMessage(stat.refused ? (stat.why.isEmpty() ? modeUnread() : stat.why) : tr("Nothing to check at the cursor: only comments or blank lines"), false, false);
        return;
    }
    toSyntaxAnalyzer *analyzer = Editor->analyzer();
    analyzer->sanitizeStatement(stat);

    const auto say = [this](const QString &text)
    {
        SyntaxChecked = text;
        Utils::toStatusMessage(text, false, false);
    };
    if (!connection().providerIs("Oracle")) // so far no support for other DBs
    {
        say(tr("The syntax check works with Oracle only"));
        return;
    }
    // DBMS_SQL.PARSE runs a DDL statement: only queries and DML are checked
    if (stat.statementType != toSyntaxAnalyzer::DML && stat.statementType != toSyntaxAnalyzer::SELECT)
    {
        say(tr("The syntax check reads queries and INSERT, UPDATE, DELETE and MERGE statements only; the statement at the cursor is none of them"));
        return;
    }
    try
    {
        toQList vals = toQuery::readQuery(connection(), SQLParseSql, toQueryParams() << stat.sql);
        // the out binds in the order of the statement: the message, then the offset
        QString message;
        int parseOffset = -1;
        if (vals.size() >= 2)
        {
            message = (QString)vals.front();
            parseOffset = vals.back().toInt();
        }
        else if (!vals.empty())
            parseOffset = vals.front().toInt();
        if (parseOffset < 0 && message.trimmed().isEmpty())
        {
            say(tr("No error found in the statement at the cursor"));
            return;
        }
        if (parseOffset >= 0)
        {
            int pos = stat.posFrom;
            pos = Editor->positionAfter(pos, parseOffset);
            Editor->gotoPosition(pos);
        }
        TLOG(1, toDecorator, __HERE__) << "Parse offset:" << parseOffset << std::endl;
        say(message.trimmed().isEmpty() ? tr("Error in the statement, at the cursor") : message.trimmed());
    }
    TOCATCH
}

void toWorksheet::slotEraseLogButton()
{
    Logging->clear();
    LastLogItem = NULL;
    m_fetchLogItem = nullptr;
    for (std::map<int, QWidget *>::iterator i = History.begin(); i != History.end(); i++)
        delete(*i).second;
    History.clear();
}

void toWorksheet::slotQueryDone(void)
{
    if (Trace && Trace->busy())
        return;
    // the Information page was asked when the statement was sent: the database
    // did not know the statement yet, so its figures are read now
    if (CurrentTab == ResourceSplitter && !m_lastQuery.sql.isEmpty())
        viewResources();

    // (an action that waits for the statements keeps Stop for itself)
    m_stopBeforeWait = false;
    stopAct->setEnabled(Editor->waitsForStatements());

    // Possibly the toConnectionSub.Schema got changed after ~toQuery
    // could be possible if something like:
    //   BEGIN
    //     EXECUTE IMMEDIATE 'ALTER SESSION SET CURRENT_SCHEMA=ABC';
    //   END;
    // was executed
    followSession();
    // TODO: LockedConnection.isNull is mandatory here. For some unknown reason slotQueryDone can be called twice for the same query
    if (!lockConnectionActClicked && LockedConnection)
    {
        try
        {
            Utils::toBusy busy;
            if ( !(*LockedConnection)->hasTransaction())
                unlockConnection();
        }
        TOCATCH
    }
    // Any kind of statement can leave changes behind, a PL/SQL block as well as DML
    if (LockedConnection)
    {
        try
        {
            Utils::toBusy busy;
            setNeedCommit(hasTransaction());
        }
        TOCATCH
    }
    lockConnectionAct->setEnabled(true);
}

void toWorksheet::saveDefaults(void)
{
}

#define ENABLETIMED "ALTER SESSION SET TIMED_STATISTICS = TRUE"
#define DISABLETIMED "ALTER SESSION SET TIMED_STATISTICS = FALSE"

void toWorksheet::slotEnableStatistic(bool ena)
{
    if (ena)
    {
        ResultTab->setTabEnabled(ResultTab->indexOf(StatTab), true);
        statisticAct->setChecked(true);
        Statistics->clear();
        if (toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::TimedStatsBool).toBool())
        {
            ///connection().setInit("STATISTICS", QString::fromLatin1(ENABLETIMED));
        }
    }
    else
    {
        ///connection().setInit("STATISTICS", QString::fromLatin1(DISABLETIMED));
        ResultTab->setTabEnabled(ResultTab->indexOf(StatTab), false);
        statisticAct->setChecked(false);
    }
}

void toWorksheet::slotDescribe(void)
{
    toCache::ObjectRef table;
    Editor->tableAtCursor(table);
    table.context = schema();
    table.first = connection().getTraits().unQuote(table.first);
    table.second = connection().getTraits().unQuote(table.second);

    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::ToplevelDescribeBool).toBool())
    {
        toDescribe * d = new toDescribe(this);
        d->changeParams(table); // this also calls QWidget::show()
    }
    else
    {
        slotUnhideResults();
        Columns->changeObject(table);
        Columns->show();
        Current = Columns;
        ResultTab->setTabEnabled(ResultTab->indexOf(Columns), true);
        ResultTab->setCurrentIndex(ResultTab->indexOf(Columns));
    }
}

void toWorksheet::slotDescribeNew(void)
{
    atCursor([this]() { describeNew(); });
}

void toWorksheet::describeNew()
{
    toSyntaxAnalyzer::statement stat = Editor->currentStatement();
    if (stat.none)
    {
        Utils::toStatusMessage(stat.refused ? (stat.why.isEmpty() ? modeUnread() : stat.why) : tr("No statement at the cursor: only comments or blank lines"), false, false);
        return;
    }
    TOMessageBox::information(this, Utils::toSQLToSql_Id(stat.sql), stat.sql);

    TLOG(1, toDecorator, __HERE__) << "sql_id lf: " << Utils::toSQLToSql_Id(stat.sql) << std::endl;

#ifdef TORA_EXPERIMENTAL
    int line, col;
    QString buffer;
    QString firstWord, currentWord;
    QString txt = Editor->text();
    toSyntaxAnalyzer::statement currentStat = Editor->currentStatement();
    Editor->getCursorPosition(&line, &col);
    TLOG(1, toDecorator, __HERE__) << "describe: "
                                   << '[' << line << ',' << col << ']'
                                   << "--------------------------------------------------------------------------------" << std::endl
                                   << txt.toStdString()
                                   << std::endl;

    try
    {
        static QSet<QString> PLSQL_INTRODUCERS
        {
            "ANALYZE",            "BEGIN",            "CALL",
            "COMMIT",            "CREATE",            "DECLARE",
            "DROP",            "EXPLAIN",            "FUNCTION",
            "GRANT",            "LOCK",            "PACKAGE",
            "PACKAGE",            "PROCEDURE",            "ROLLBACK",
            "SAVEPOINT",            "SET",            "TRUNCATE"
        };
        static QSet<QString> DML_INTRODUCERS
        {
            "WITH", "SELECT", "INSERT", "UPDATE", "DELETE", "MERGE"
        };

        std::unique_ptr <SQLParser::Statement> stmt;
        std::unique_ptr <SQLLexer::Lexer> lexer = LexerFactTwoParmSing::Instance().create("OracleGuiLexer", currentStat.sql, "");
        firstWord = lexer->firstWord();
        currentWord = lexer->wordAt(SQLLexer::Position(line, col));

        if (PLSQL_INTRODUCERS.contains(firstWord.toUpper()))
        {
            std::cout << "PLSQL:" << std::endl;
            stmt = SQLParser::parseStatement("OraclePLSQL", txt, "");
            std::cout << stmt->root()->toStringRecursive().toStdString() << std::endl;
        }
        else if (DML_INTRODUCERS.contains(firstWord.toUpper()))
        {
            std::cout << "SQL:" << std::endl;
            stmt = SQLParser::parseStatement("OracleDML", txt, "");
            std::cout << stmt->root()->toStringRecursive().toStdString() << std::endl;
        }
        else
        {
            std::cout << "Unknown:" << firstWord.QString::toStdString() << std::endl;
            throw QString("Unknown word %1").arg(firstWord);
        }

        SQLParser::Position cursor(line + 1, col);
        SQLParser::Statement::token_const_iterator currentToken = stmt->begin();
        for (SQLParser::Statement::token_const_iterator j = stmt->begin(); j != stmt->end(); ++j)
        {
            if ( j->getPosition() > cursor)
                break;
            if ( j->getPosition() == cursor)
            {
                currentToken = j;
                break;
            }
            if (j->isLeaf())
                currentToken = j;
        }

        SQLParser::Statement::token_const_iterator_to_root stackPath(&*currentToken);
        QTextStream buf(&buffer);

        buf << "Cursor position: " << cursor.toString() << "\n"
            << "Detail for the token: " << currentToken->toString() << "\n"
            << "Positon: " << currentToken->getPosition().toString() << "\n"
            << "Token AType: " << currentToken->getTokenATypeName() << '\n'
//            << "Token Type: " << currentToken->getTokenTypeString() << '\n'
            ;

        buf << "AST path:\n";

        QList<QString> stack;
        while (stackPath->parent())
        {
            QString t = stackPath->toString() + '(' + stackPath->getTokenATypeName() + ')';
            stack.push_back(t);
            stackPath++;
        }

        buf << "Token depth: " << stack.size() << '\n';
        QString padding;
        while (!stack.empty())
        {
            buffer += padding + stack.takeLast() + '\n';
            padding += "  ";
        }
        buf << '\n';

        switch (currentToken->getTokenType())
        {
            case SQLParser::Token::L_TABLEALIAS:
            case SQLParser::Token::S_SUBQUERY_NESTED:
            case SQLParser::Token::L_SUBQUERY_ALIAS:
                QList<const SQLParser::Token*> d = stmt->declarations(currentToken->toString());
                while (!d.empty())
                {
                    const SQLParser::Token *alias = d.takeFirst();
                    buf << "Table alias: " << currentToken->toString() << " => " << '\n'
                        << alias->toStringRecursive() << '\n';
                }

                SQLParser::Token const* e = stmt->translateAlias (currentToken->toString(), &*currentToken);
                if (e)
                {
                	buf << currentToken->toString() << " is alias for: " << e->toStringRecursive();
                }
                break;
        }

    }
    catch ( SQLParser::ParseException const &)
    {
        buffer = "Parser error\n";
    }
    catch ( QString const& e)
    {
        buffer = "Parser error: " + e;
    }
    TOMessageBox::information (this, currentWord, buffer );
    //currentToken->parent()->toStringRecursive() );

    return;
#endif
}

void toWorksheet::slotExecuteSaved(QAction *act)
{
    QString sql = act->data().toString();
    if (!sql.isEmpty())
    {
        try
        {
            query(sql, Normal);
        }
        TOCATCH;
    }
}

void toWorksheet::slotInsertSaved(QAction *act)
{
    QString sql = act->data().toString();
    if (!sql.isEmpty())
    {
        Editor->setFocus();
        Editor->insertAndSelect(sql, false);
    }
}

void toWorksheet::slotShowSaved()
{
    SavedMenu->clear();

    QSettings settings;
    settings.beginGroup("toWorksheet");

    QList<QVariant> statements = settings.value("sql").toList();
    QAction *last = 0;
    for (const QVariant &v : std::as_const(statements))
    {
        QAction *a = new QAction(v.toString().left(50), SavedMenu);
        a->setData(v.toString());
        SavedMenu->insertAction(last, a);
        last = a;
    }
    // an empty menu does not open: it says so
    if (statements.isEmpty())
        SavedMenu->addAction(tr("(nothing saved: Save last SQL keeps the statement last run)"))->setEnabled(false);
}

void toWorksheet::slotShowInsertSaved()
{
    InsertSavedMenu->clear();

    QSettings settings;
    settings.beginGroup("toWorksheet");

    QList<QVariant> statements = settings.value("sql").toList();
    QAction *last = 0;
    for (const QVariant &v : std::as_const(statements))
    {
        QAction *a = new QAction(v.toString().left(50), InsertSavedMenu);
        a->setData(v.toString());
        InsertSavedMenu->insertAction(last, a);
        last = a;
    }
    // an empty menu does not open: it says so
    if (statements.isEmpty())
        InsertSavedMenu->addAction(tr("(nothing saved: Save last SQL keeps the statement last run)"))->setEnabled(false);
}


void toWorksheet::slotRemoveSaved(QAction *action)
{
    QSettings settings;
    settings.beginGroup("toWorksheet");

    QList<QVariant> statements = settings.value("sql").toList();
    statements.removeAll(action->data().toString());
    settings.setValue("sql", statements);
}


void toWorksheet::slotSaveLast()
{
    if (m_lastAsked.firstWord.isEmpty())
    {
        Utils::toAskUser(this, QMessageBox::Warning, tr("No SQL to save"), tr("You haven't executed any SQL yet"), QStringList() << tr("&Ok"));
        return;
    }

    QSettings settings;
    settings.beginGroup("toWorksheet");

    QString sql = m_lastAsked.sql.trimmed();
    if (!sql.endsWith(";"))
        sql += ";";

    QList<QVariant> statements = settings.value("sql").toList();
    if (statements.indexOf(sql) > -1)
        return;                 // already in list

    statements.append(sql);
    settings.setValue("sql", statements);
}

void toWorksheet::insertStatement(const QString &str)
{
    QString txt = Editor->text();

    int i = txt.indexOf(str);

    if (i >= 0)
    {
        int startCol, endCol;
        int startRow, endRow;

        Editor->findPosition(i, startRow, startCol);
        Editor->findPosition(i + str.length(), endRow, endCol);

        if (endCol < Editor->text(endRow).size())
        {
            if (Editor->text(endRow).at(endCol) == ';')
                endCol++;
        }
        Editor->setSelection(startRow, startCol, endRow, endCol);
    }
    else
    {
        QString t = str;
        if (str.right(1) != ";")
        {
            t += ";";
        }

        Editor->insertAndSelect(t, true);
    }
}

void toWorksheet::slotExecutePreviousLog(void)
{
    if (sayHeld())
        return;
    Result->slotStop();

    saveHistory();

    toTreeWidgetItem *item = Logging->currentItem();
    if (item)
    {
        toTreeWidgetItem *pt = Logging->firstChild();
        while (pt && pt->nextSibling() != item)
            pt = pt->nextSibling();

        if (pt)
            Logging->setSelected(pt, true);
    }
}

// A row of Messages shows its statement and its answer on one line; the
// whole of both is what the row gives for the editor, a copy or a drag
namespace
{
    struct toLoggedText
    {
        QString Whole[2];
        // a password stood in the statement: the row has ******** in its place
        bool Secret = false;
        virtual ~toLoggedText() = default;
    };
    template <class Row> class toLoggedRow : public Row, public toLoggedText
    {
        public:
            using Row::Row;
            QString allText(int col) const override
            {
                return col >= 0 && col < 2 && !Whole[col].isNull() ? Whole[col] : Row::allText(col);
            }
    };
    QString loggedWhole(toTreeWidgetItem *item, int col)
    {
        if (toLoggedText *logged = dynamic_cast<toLoggedText*>(item))
            if (!logged->Whole[col].isNull())
                return logged->Whole[col];
        toResultViewItem *row = dynamic_cast<toResultViewItem*>(item);
        return row ? row->allText(col) : QString();
    }
}

// What the server remarked on a statement whose rows were shown before its
// end: behind what its Messages row says, and on the status line.
void toWorksheet::slotResultRemarked(const toQueryRemarks &remarks)
{
    const QString remarked = toRemarksMessage(remarks);
    // the row may be gone with the log cleared or trimmed
    if (m_resultLogItem && (!Logging || Logging->indexOfTopLevelItem(m_resultLogItem) < 0))
        m_resultLogItem = nullptr;
    if (!m_resultLogItem)
    {
        Utils::toStatusMessage(remarked, false, false);
        return;
    }
    const QString had = loggedWhole(m_resultLogItem, 1);
    const QString now = had.contains(remarked) ? had : toWithRemarks(had, remarks);
    if (toLoggedText *logged = dynamic_cast<toLoggedText*>(m_resultLogItem))
        logged->Whole[1] = now;
    m_resultLogItem->toTreeWidgetItem::setText(1, now.simplified().left(2000));
    m_resultLogItem->setToolTip(1, now);
    Utils::toStatusMessage(now, false, false);
}

void toWorksheet::slotExecuteLog(void)
{
    if (sayHeld())
        return;
    Result->slotStop();

    saveHistory();

    toTreeWidgetItem *ci = Logging->currentItem();
    toResultViewItem *item = dynamic_cast<toResultViewItem *>(ci);
    if (item)
    {
        const QString logged = loggedWhole(item, 0);
        insertStatement(logged);
        // the password is not kept: the statement is back for the user to complete, not to be sent
        const toLoggedText *row = dynamic_cast<toLoggedText*>(ci);
        const bool secret = row && row->Secret;
        if (secret)
            Utils::toStatusMessage(tr("The statement had a password, which TOra does not keep: ******** stands in its place. "
                                      "Type the password there before running the statement."), false, false);

        if (item->text(4).isEmpty())
        {
            if (!secret && toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::ExecLogBool).toBool())
            {
                query(logged, Normal);
            }
        }
        else
        {
            std::map<int, QWidget *>::iterator i = History.find(item->text(4).toInt());
            slotChangeResult(ResultTab->currentIndex());
            if (i != History.end() && (*i).second)
            {
                Current->hide();
                Current = (*i).second;
                Current->show();
            }
        }
    }
}

void toWorksheet::slotExecuteNextLog(void)
{
    if (sayHeld())
        return;
    Result->slotStop();

    saveHistory();

    toTreeWidgetItem *item = Logging->currentItem();
    if (item && item->nextSibling())
    {
        toResultViewItem *next = dynamic_cast<toResultViewItem *>(item->nextSibling());
        if (next)
            Logging->setSelected(next, true);
    }
}

void toWorksheet::slotPoll(void)
{
    Started->setText(duration(Time.elapsed(), false));
}

void toWorksheet::slotSaveStatistics(void)
{
    std::map<QString, QString> stmt;
}


void toWorksheet::slotSetCaption(void)
{
    QString name = WorksheetTool.name();

    QString filename;
    if (!Editor->filename().isNull() && !Editor->filename().isEmpty())
    {
        QFileInfo file(Editor->filename());
        filename = file.fileName();
    }
    else
    {
        if (m_untitled == 0)
        {
            static int made = 0;
            m_untitled = ++made;
        }
        filename = m_untitled == 1 ? tr("Untitled") : tr("Untitled %1").arg(m_untitled);
    }

    name += (Editor->isModified() ?
             QString(" - *") :
             QString(" - ")) + filename;
    if (Trace && Trace->recording())
        name += tr("  ● Tracing");
    toToolWidget::setCaption(name);
}

toToolWidget* toWorksheet::fileWorksheet(const QString &file)
{
    toWorksheet *worksheet = static_cast<toWorksheet*>(WorksheetTool.createWindow());
    worksheet->editor()->openFilename(file);
    worksheet->slotSetCaption();

    return worksheet;
}

void toWorksheet::slotReexecute(void)
{
    if (Trace && Trace->blocksCommand())
        return;
    if (m_lastAsked.sql.isEmpty())
    {
        Utils::toStatusMessage(tr("No statement has been executed in this worksheet yet"));
        return;
    }
    query(m_lastAsked, Normal, DontSelectQueryEnum);
}

// The last statement gives rows and changes nothing (EXPLAIN is left out:
// with ANALYZE it carries the statement out).
bool toWorksheet::lastOnlyReads()
{
    if (m_lastAsked.sql.isEmpty())
        return false;
    static const QStringList reads { "SELECT", "WITH", "TABLE", "VALUES", "SHOW", "DESCRIBE", "DESC" };
    const QString bare = toScriptSplit::bare(m_lastAsked.sql, scriptDialect(connection()));
    static const QRegularExpression opened("^[(\\s]+");
    return reads.contains(QString(bare).remove(opened).section(' ', 0, 0)) && !changesRows(m_lastAsked, connection(), textModes());
}

void toWorksheet::slotRefreshSetup(void)
{
    bool ok = false;
    int num = QInputDialog::getInt(this,
                                   tr("Enter refreshrate"),
                                   tr("Refresh rate of query in seconds"),
                                   RefreshSeconds,
                                   0,
                                   1000000,
                                   1,
                                   &ok);
    if (ok)
    {
        RefreshSeconds = num;
        RefreshTimer.start(num * 1000);
    }
    else
        RefreshTimer.stop();
}

void toWorksheet::slotStop(void)
{
    // nothing was sent yet: that action alone is stopped, and what ran
    // before it is left as it is
    if (Editor->dropWaiting())
    {
        ++m_target;
        Utils::toStatusMessage(tr("Stopped before the statement was sent: nothing was run"), false, false);
        return;
    }
    RefreshTimer.stop();
    // asked before the stop: it ends the statement, and with no transaction
    // open that is over (and Stop greyed) by the time it returns
    const bool waiting = stopAct->isEnabled() && !m_FirstDataReceived;
    Result->slotStop();
    if (waiting)
        stoppedWaiting();
}

// A statement stopped before it gave a result: its error is dropped on the
// way (it is no failure), so nothing said what became of it. The list of
// statements says "Cancelled.", as Run Script does.
void toWorksheet::slotStoppedByUser(bool waiting)
{
    if (waiting)
        stoppedWaiting();
}

void toWorksheet::stoppedWaiting(void)
{
    if (m_FirstDataReceived)
        return;
    Poll.stop();
    m_FirstDataReceived = true;
    const QString said = tr("Cancelled.");
    if (m_assistantDone)
    {
        const auto tell = std::move(m_assistantDone);
        m_assistantDone = nullptr;
        tell(true, said);
    }
    // the status line has the session's own words already (what was undone)
    addLog(said, m_lastQuery.sql);
    slotQueryDone();
}

QAction *toWorksheet::traceAction() const
{
    return Trace ? Trace->pageAction : nullptr;
}

void toWorksheet::newTraceTab()
{
    if (auto *tab = qobject_cast<toWorksheet *>(WorksheetTool.createWindow()))
        tab->traceAction()->trigger();
}

void toWorksheet::setConnection(toConnection &conn)
{
    if (Trace && Trace->holds())
    {
        Utils::toStatusMessage(tr("Stop SQL Trace before switching this editor to another connection."));
        return;
    }
    toToolWidget::setConnection(conn);
}

// The tab's session on the connection it leaves ends as when the tab closes,
// and nothing of that connection is run again on the next one.
bool toWorksheet::leaveConnection()
{
    const toEventQuery::Fetch state = Result->fetchState();
    if (working() || state == toEventQuery::Fetch::Reading || state == toEventQuery::Fetch::Paused)
    {
        Utils::toStatusMessage(tr("This tab is still running a statement or reading its rows: stop it or wait for it, "
                                  "then choose the connection again."), false, false);
        return false;
    }
    unlockConnection();
    if (LockedConnection)
        return false;
    Result->slotStop();
    m_lastAsked = m_lastQuery = toSyntaxAnalyzer::statement();
    return true;
}

void toWorksheet::slotChangeConnection(void)
{
    if (Trace)
        Trace->connectionChanged();
    Editor->setPostgreSqlHighlighting(connection().providerIs("QPSQL"));
    dropPending();
    if (!lockConnectionActClicked)
        unlockConnection();
    lockConnectionAct->setEnabled(true);
}

void toWorksheet::slotLockConnection(bool enabled)
{
    if (Trace && Trace->holds())
    {
        if (enabled && Trace->recording())
        {
            lockConnectionActClicked = true;
            showKept();
            return;
        }
        QSignalBlocker block(lockConnectionAct);
        lockConnectionAct->setChecked(lockConnectionActClicked);
        Utils::toStatusMessage(tr("Stop SQL Trace before changing the session lock."));
        return;
    }
    if (enabled)
    {
        lockConnection();
    } else {
        unlockConnection();
    }
    lockConnectionActClicked = enabled;
    showKept();
}

void toWorksheet::slotEnableOutput(bool enabled)
{
    if (Trace && Trace->busy())
        return;
    if(enabled)
    {   // DDBMS_OUTPUT works with locked connection only
        lockConnectionAct->setChecked(true); // this emits signal to slotLockConnection see @ref unlockConnection for opposite action

        Output->setConnection(LockedConnection);
    }
    Output->setEnabled(enabled);
}

void toWorksheet::slotRefreshModel(class toResultModel *model)
{
	ResultModel = model;
	if (ResultModel)
	{
		connect(ResultModel, &toResultModel::lastResult, this, &toWorksheet::slotLastResult);
		connect(ResultModel, &toResultModel::remarked, this, &toWorksheet::slotResultRemarked);
	}
}

void toWorksheet::lockConnection()
{
    if (LockedConnection) // Do not lock connection twice
    {
        // Before each statement: the session the tab holds is told the schema
        // shown where it is in another, picked since or changed by the server.
        if (const QString chosen = schema(); !chosen.isEmpty() && ((*LockedConnection).Schema != chosen || (*LockedConnection)->schema() != chosen))
        {
            (*LockedConnection).Schema = chosen;
            (*LockedConnection).SchemaInitialized = false;
        }
        return;
    }

    try
    {
        QSharedPointer<toConnectionSubLoan> conn(new toConnectionSubLoan(connection(), schema()));
        this->LockedConnection = conn;
        // how the server knows this session, read now that it is idle: it
        // is asked for while a statement runs in it (the assistant's
        // running_statement), and a busy session is not to be asked
        m_sessionIds.clear();
        try
        {
            for (const toQValue &id : (*LockedConnection)->sessionId())
                m_sessionIds << id.displayData();
        }
        catch (...)
        {
            m_sessionIds.clear();
        }

        //Utils::toBusy busy;
        //toQuery schema(*LockedConnection, toSQL::string("Global:CurrentSchema", connection()), toQueryParams());
        //QString value = schema.readValue();
        //Schema->setSelected(value);
        //Schema->refresh();
        //connection().setDefaultSchema(value);

        bool oldVal = lockConnectionAct->blockSignals(true);
        lockConnectionAct->setChecked(true);
        lockConnectionAct->blockSignals(oldVal);
    }
    catch (const QString &str)
    {
        bool oldVal = lockConnectionAct->blockSignals(true);
        lockConnectionAct->setChecked(false);
        lockConnectionAct->blockSignals(oldVal);
        Utils::toStatusMessage(str);
    }

}

void toWorksheet::unlockConnection()
{
    if (Trace && Trace->holds())
        return;
    // If User refused to unlock
    if (!checkUnlockConnection())
    {
        bool oldVal = lockConnectionAct->blockSignals(true);
        lockConnectionAct->setChecked(true);
        lockConnectionAct->blockSignals(oldVal);


        return;
    }

    // Release connection from child toOutputWidget 1st
    outputAct->setChecked(false);

    if (Trace)
        Trace->retireKeptSession();
    this->LockedConnection.clear();
    m_sessionIds.clear();
    lockConnectionActClicked = false;
    showKept();
    bool oldVal = lockConnectionAct->blockSignals(true);
    lockConnectionAct->setChecked(false);
    lockConnectionAct->setEnabled(true);
    lockConnectionAct->blockSignals(oldVal);

    setNeedCommit(false);
}

bool toWorksheet::checkUnlockConnection()
{
    try
    {
        if (!this->hasTransaction())
            return true;

        QString str = m_unlockNote + tr("This session has uncommitted changes.\n\n"
                                        "Commit saves them, Rollback discards them, Cancel leaves the session open.");
        switch (Utils::toAskUser(this, QMessageBox::Warning, tr("Uncommitted changes"), str, QStringList() << tr("&Commit") << tr("&Rollback") << tr("Cancel"), 2, 2, { 1 }))
        {
            case 0:
                (*LockedConnection)->commit();
                return true;
            case 1:
                (*LockedConnection)->rollback();
                return true;
            case 2:
                return false;
        }
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
        if ((*LockedConnection)->isBroken() || !(*LockedConnection)->hasTransaction())
            return true;
    }
    return false;
}

// The fewest rows of a query a script writes out; the grid of the last
// query holds them all.
const int toWorksheet::ScriptOutputRows = 500;

void toWorksheet::scriptSay(const QString &text)
{
    if (text.trimmed().isEmpty())
        return;
    // a blank line between what one statement gave and the next
    ScriptOutput->appendPlainText((ScriptOutput->document()->isEmpty() ? QString() : QStringLiteral("\n")) + text.trimmed());
}

void toWorksheet::scriptSayGrid()
{
    QAbstractItemModel *model = Result->model();
    if (!model)
        return;
    // the grid's first column is the row's number
    QStringList headings;
    QList<bool> numeric;
    for (int c = 1; c < model->columnCount(); c++)
    {
        headings << model->headerData(c, Qt::Horizontal, Qt::DisplayRole).toString();
        numeric << (model->rowCount() > 0
                    && (model->data(model->index(0, c), Qt::TextAlignmentRole).toInt() & Qt::AlignRight));
    }
    if (headings.isEmpty())
        return;
    QList<QStringList> rows;
    const int held = qMin(model->rowCount(), ScriptOutputRows);
    for (int r = 0; r < held; r++)
    {
        QStringList row;
        for (int c = 1; c < model->columnCount(); c++)
            row << model->data(model->index(r, c), Qt::DisplayRole).toString();
        rows << row;
    }
    const bool more = model->rowCount() > held || model->canFetchMore(QModelIndex());
    scriptSay(toScriptOutput::table(headings, rows, numeric) + QLatin1Char('\n')
              + (more ? tr("The first %1 rows are shown; all of them are in the Result tab.").arg(rows.size())
                 : toScriptOutput::counted(rows.size(), false)));
}

void toWorksheet::addLog(const QString &result, const QString &statement)
{
    // the statement that ran: a script's are not the last one run alone
    const QString sql = statement.isEmpty() ? m_lastQuery.sql : statement;
    using namespace ToConfiguration;
    QString dur = duration(Time.elapsed());
    // whole and the same everywhere: a short local form was cut and read two ways
    QString now = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    toResultViewItem *item = NULL;

    if (!toConfigurationNewSingle::Instance().option(Worksheet::LogMultiBool).toBool())
    {
        if (!toConfigurationNewSingle::Instance().option(Worksheet::LogAtEndBool).toBool())
            item = new toLoggedRow<toResultViewItem>(Logging, nullptr);
        else
            item = new toLoggedRow<toResultViewItem>(Logging, LastLogItem);
    }
    else if (!toConfigurationNewSingle::Instance().option(Worksheet::LogAtEndBool).toBool())
        item = new toLoggedRow<toResultViewMLine>(Logging, nullptr);
    else
        item = new toLoggedRow<toResultViewMLine>(Logging, LastLogItem);

    LastLogItem = item;
    // the list is read by whoever stands behind the user: no password in it.
    // And the row gives its statement back to the editor, to a copy or a
    // drag: with the stars alone, which no database takes for a value
    const QString whole = toPasswordMask::unusable(sql);
    item->setText(0, whole);
    // the error's own words: it starts with a line break, and the list shows
    // the first line, so a failed statement read "..."
    item->setText(1, toPasswordMask::mask(result.trimmed()));
    // shown on one line as far as the column goes, not its first line alone;
    // the whole of both when the pointer rests on the row
    const QString said = toPasswordMask::mask(result.trimmed());
    // what is shown is not the statement: that is kept whole beside it, for the editor
    if (toLoggedText *logged = dynamic_cast<toLoggedText*>(item))
    {
        logged->Whole[0] = whole;
        logged->Whole[1] = said;
        logged->Secret = whole != sql;
    }
    item->toTreeWidgetItem::setText(0, whole.simplified().left(2000));
    item->toTreeWidgetItem::setText(1, said.simplified().left(2000));
    item->setToolTip(0, whole.size() > 6000 ? whole.left(6000) + QStringLiteral("\n...") : whole);
    // the list cuts what it shows; the row is not the place to read a long statement
    item->setToolTip(1, said);
    item->setText(2, now);
    item->setText(3, dur);
    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Worksheet::HistoryErrorBool).toBool())
        item->setText(4, QString::number(LastID));

    toResultViewItem *citem= dynamic_cast<toResultViewItem *>(Logging->currentItem());
    if (!citem || loggedWhole(citem, 0) != whole)
    {
        bool oldState = Logging->blockSignals(true);
        Logging->setSelected(item, true);
        Logging->ensureItemVisible(item);
        Logging->blockSignals(oldState);
    }
}

void toWorksheet::assistantRan(const QString &statement, const QString &result)
{
    addLog(tr("%1 (run by the assistant)").arg(result.trimmed()), statement);
    // the worksheet's clock times the user's statements, not this one
    if (LastLogItem)
        LastLogItem->setText(3, QString());
}

bool toWorksheet::ranAsItStands(const QString &sql) const
{
    if (RanAtRevision != TextRevision || RanSql.trimmed().isEmpty())
        return false;
    const toScriptSplit::Dialect dialect = scriptDialect(connection());
    return toScriptSplit::bare(RanSql, dialect).simplified() == toScriptSplit::bare(sql, dialect).simplified();
}

void toWorksheet::queryStarted(const toSyntaxAnalyzer::statement &stat)
{

}

toWorksheetSetting::toWorksheetSetting(toTool *tool, QWidget* parent, const char* name)
    : QWidget(parent)
    , toSettingTab("worksheet.html#preferences")
    , Tool(tool)
{

    setupUi(this);
    // the keys as this system writes them
    for (int i = 0; i < KeyboardSchemeInt->count(); ++i)
        KeyboardSchemeInt->setItemText(i, KeyboardSchemeInt->itemText(i)
                                       .replace(QStringLiteral("Ctrl+E"), QKeySequence(Qt::CTRL | Qt::Key_E).toString(QKeySequence::NativeText))
                                       .replace(QStringLiteral("Ctrl+Return"), QKeySequence(Qt::CTRL | Qt::Key_Return).toString(QKeySequence::NativeText)));
    connect(FileChoose, &QPushButton::clicked, this, &toWorksheetSetting::slotChooseFile);
    toSettingTab::loadSettings(this);
}


void toWorksheetSetting::saveSetting(void)
{
    toSettingTab::saveSettings(this);
}


void toWorksheetSetting::slotChooseFile(void)
{
    QString str = Utils::toOpenFilename(AutoLoad->text(), QString(), this);
    if (!str.isEmpty())
        AutoLoad->setText(str);
}
