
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

#pragma once

#include <functional>
#include "core/toqueryremarks.h"
#include "core/tosubstitution.h"
#include "core/toconnection.h"
#include "core/toconfenum.h"
#include "core/tosettingtab.h"
#include "core/tocontextmenu.h"
#include "widgets/totoolwidget.h"
#include "ui_toworksheetsetupui.h"

#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QSharedPointer>
#include <QLabel>
#include <QAction>
#include <QToolBar>

#include <map>

#include "core/tosyntaxanalyzer.h"

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("widgets/totreewidget.h")

class QComboBox;
class QLabel;
class QSplitter;
class QMdiSubWindow;

class QProgressDialog;
namespace toScriptSplit { struct Statement; }
class QPlainTextEdit;
class toWorksheetTrace;
class toWorksheetText;
class toWorksheetEditor;
class toHighlightedEditor;
class toListView;
class toResultBar;
class toResultCols;
class toResultCombo;
class toResultSchema;
class toResultItem;
class toResultModel;
class toResultPlanExplain;
class toResultTableView;
class toResultStats;
class toTabWidget;
class toTreeWidgetItem;
class toEditableMenu;
class toRefreshCombo;
class toOutputWidget;

namespace ToConfiguration
{
    class Worksheet : public ConfigContext
    {
            Q_OBJECT;
        public:
            Worksheet() : ConfigContext("Worksheet", ENUM_REF(Worksheet,OptionTypeEnum)) {};
            enum OptionTypeEnum
            {
                AutoSaveBool  = 7000      // #define CONF_AUTO_SAVE
                , CheckSaveBool           // #define CONF_CHECK_SAVE
                , LogAtEndBool            // #define CONF_LOG_AT_END
                , LogMultiBool            // #define CONF_LOG_MULTI
                , StatisticsBool          // #define CONF_STATISTICS
                , TimedStatsBool          // #define CONF_TIMED_STATS
                , DisplayNumberColumnBool // #define CONF_NUMBER (Display row number)
                , MoveToErrorBool         // #define CONF_MOVE_TO_ERR
                , HistoryErrorBool        // #define CONF_HISTORY (Save previous results)
                , ExecLogBool             // #define CONF_EXEC_LOG
                , ToplevelDescribeBool    // #define CONF_TOPLEVEL_DESCRIBE
                , AutoLoad                // #define CONF_AUTO_LOAD (Default file)
                , KeyboardSchemeInt       // a value of KeyboardScheme
                , SubstitutionBool        // "&name" asks for a value (Oracle), as SQL*Plus and Toad
            };
            Q_ENUM(OptionTypeEnum)
            /** Which keys run, explain and describe in the worksheet */
            enum KeyboardScheme
            {
                ToadKeys,   // F9 statement, F5 script, Ctrl+E explain plan
                ClassicKeys // TOra's: Ctrl+Return statement, F8 all, F9 step, F5 again, F6 explain plan
            };
            QVariant defaultValue(int option) const;
    };
};

class toWorksheet : public toToolWidget, public toContextMenuHandler
{
        Q_OBJECT;
    public:
        typedef toToolWidget super;

        toWorksheet(QWidget *parent, toConnection &connection, bool autoLoad = true);
        virtual ~toWorksheet();
        QAction *traceAction() const;
        void setConnection(toConnection &conn) override;

        bool hasTransaction() const override;

        QList<QAction*> viewActions() override;

        toWorksheetText *editor(void);

        /** Run one statement as if the user had, with its result shown
         * here and its transaction the worksheet's, and say how it went:
         * for the assistant, after the user has agreed to the statement.
         * Exactly the text given is run: nothing is read from the editor.
         * @param type what kind of statement it is
         * @param done error: it failed; message: what the database said */
        void runForAssistant(const QString &sql, toSyntaxAnalyzer::statementClassEnum type,
                             std::function<void(bool error, const QString &message)> done);
        /** While it lives, what is started in the worksheet is the assistant's
         *  doing: an action it chose for the user. Its statements are run
         *  where the server sees one in each, as those of runForAssistant. */
        class OfAssistant
        {
            public:
                explicit OfAssistant(toWorksheet *sheet, bool on = true);
                ~OfAssistant();
                OfAssistant(const OfAssistant &) = delete;
                OfAssistant &operator=(const OfAssistant &) = delete;
            private:
                QPointer<toWorksheet> Sheet;
                bool Before = false;
        };
        /** A statement the assistant ran in this worksheet's session, outside the
         *  editor: a line in Messages, so that the user sees what was done here. */
        void assistantRan(const QString &statement, const QString &result);
        /** The session of this worksheet, held for it from now on: for a script the user has agreed to */
        QSharedPointer<toConnectionSubLoan> assistantLoan();
        /** Something was run in that session: show whether it left changes to commit */
        void assistantRan();
        /** The last statement executed into the grid, and when; empty if none */
        QString lastStatement(QDateTime *when = nullptr) const
        {
            if (when)
                *when = m_lastQueryAt;
            return m_lastQuery.sql;
        }

        bool canHandle(const toConnection &) override;
        bool leaveConnection() override;


        static toToolWidget* fileWorksheet(const QString &file);

        virtual void commitChanges();
        virtual void rollbackChanges();

        QString schema() const override;

        enum execTypeEnum
        {
            //! Display results in result tab
            Normal,
            //! Don't display results, just send statements to the DB
            Direct,
            //! Don't run query, just parse it. (Check syntax etc.)
            Parse,
            //! Call explain plan
            OnlyPlan
        };

        enum selectionModeEnum
        {
            DontSelectQueryEnum = false,
            SelectQueryEnum = true
        };

    public slots:
        /**
         * Updates tool caption.
         */
        void slotSetCaption(void);
        bool slotClose();

    protected slots:

        void slotSchemaChanged(const QString &);
        void slotConnectionChanged(void);
        void slotRefresh();
        void slotExecute();
        void slotParse();
    public:
        /** What the last syntax check (slotParse) said. */
        QString syntaxChecked() const { return SyntaxChecked; }
    private:
        QString SyntaxChecked;
    protected slots:
        void slotExecuteAll();
        void slotExecuteStep();
        /** Debug: the PL/SQL block or CALL at the cursor run in the PL/SQL Debugger (docs/DEBUG-FROM-EDITOR.md) */
        void slotDebug();
    private:
        // what the slots of these names do once the statements of the text are known
        void executeStep();
        void atCursor(std::function<void()> then);
        /** Whatever waits for the statements of the text is not to run:
         * where it would run has changed */
        void dropPending();
        bool m_ofAssistant = false; // OfAssistant
        int m_target = 0; // counted up whenever the connection, the schema or the window changes
        bool m_stopBeforeWait = false; // Stop as it stood before an action began to wait
        void parseAtCursor();
        void describeNew();
    protected slots:
        /** Re-execute Last Statement: once */
        void slotReexecute();
        void slotDescribe();
        void slotDescribeNew();
        void slotEraseLogButton();
        void slotChangeResult(int);
        void slotWindowActivated(toToolWidget*) override;
        void slotQueryDone(void);
        void slotEnableStatistic(bool);
        void slotExplainPlan(void);
        void slotToggleStatistic(void);
        void slotShowInsertSaved(void);
        void slotShowSaved(void);
        void slotInsertSaved(QAction *);
        void slotExecuteSaved(QAction *);
        void slotRemoveSaved(QAction *);
        void slotExecutePreviousLog(void);
        void slotExecuteNextLog(void);
        void slotExecuteLog(void);
        void slotFirstResult(const QString &sql, const toConnection::exception &result, bool error);
        void slotLastResult(const QString &message, bool error);
        void slotResultRemarked(const toQueryRemarks &remarks);
        void slotSaveLast(void);
        void slotSaveStatistics(void);
        void slotRefreshSetup(void);
        void slotStop(void);
    public:
        /** Whether its Stop button is lit: a statement of it runs */
        bool stopEnabled() const { return stopAct->isEnabled(); }
        /** Its Stop button, pressed for it (File > Stop All Queries) */
        void stopStatement() { slotStop(); }
        /** A statement of this worksheet is at work in its session and has
         * not answered yet, or Run Script runs: the session is taken. A
         * query that has given rows and holds more is not at work. */
        bool working() const;
        /** How many actions on the statement at the cursor were run, in all worksheets: for the tests */
        static int atCursorRun();
        /** The statement last run for the assistant was committed by "auto commit" */
        /** The user ran this statement of the editor's text by itself, and
         *  the text has not changed since: they have left it, though it has
         *  no written end. */
        bool ranAsItStands(const QString &sql) const;

        bool autoCommitted() const
        {
            return m_autoCommitted;
        }
        /** What is at work, for a look at it from another session: the ids
         * the server knows the worksheet's session by (as
         * toConnectionSub::sessionId gives them, read while it was idle),
         * the statement and how long it has run. */
        struct Work
        {
            bool working = false;
            QStringList session;
            QString sql;
            qint64 seconds = 0;
        };
        Work work() const;
        /** Whether the tab keeps its session between statements: by "Lock
         * connection", or since a statement that changed the session's state. */
        bool keepsSession() const { return lockConnectionActClicked; }
        /** How the session that runs this tab's statements reads text
         * (toScriptSplit::TextMode; MySQL's sql_mode): the tab's own session
         * when it keeps one, else a session as the connection opens it. */
        Q_INVOKABLE int textModes() const;
        /** Whether the tab's own session has the database commit each change
         *  as its statement ends (toConnectionSub::commitsEachStatement) */
        bool sessionCommits() const;

        /** The actions that follow the cursor (Debug) say what holds for the
         *  text as it stands: false while that is still being worked out */
        Q_INVOKABLE bool actionsSettled() const;
        static QString modeUnread();
    protected slots:
        void slotStoppedByUser(bool waiting);
        void stoppedWaiting(void);
        bool resultGivesWay();
        /** Why the result holds the session (it waits for a choice on its
         * line, or skips rows), or empty. Said, and nothing new runs. */
        QString resultHeld() const;
        bool sayHeld() const;
        void slotLockConnection(bool);
        void slotEnableOutput(bool);
        void slotRefreshModel(toResultModel*);

    protected:
        void changeEvent(QEvent *event) override;
        void closeEvent(QCloseEvent *event) override;

        void focusInEvent(QFocusEvent *e) override;
        void focusOutEvent(QFocusEvent *e) override;
        bool eventFilter(QObject *watched, QEvent *event) override;

        // Overridden from toContextMenuHandler
        void handle(QObject *obj, QMenu *menu) override;
    private slots:
        void slotPoll(void);
        void slotChangeConnection(void);

        void slotUnhideResults(const QString &, const toConnection::exception &, bool);
        void slotUnhideResults(void);
        // the Messages tab in front, where a statement that returns no rows
        // says what it did ("1320 rows deleted."), as Toad does
        void showMessages(void);
        void slotResultsPane(bool show);
        void fillOverflow(void);

    private:

        class BatchExecException : public std::exception
        {
        };

        bool describe(toSyntaxAnalyzer::statement const&);

        QString duration(int, bool hundreds = true);
        void saveHistory(void);
        void viewResources(void);

        void query(QString const& text, execTypeEnum type);
        void query(toSyntaxAnalyzer::statement const&, execTypeEnum type, selectionModeEnum = SelectQueryEnum);
        void querySelection(execTypeEnum type);
        int runScript(const QString &text, int firstLine, bool selection);
        static const int ScriptOutputRows;
        bool m_scriptTail = false;   // the query that ended a script is being read by the grid
        int m_scriptTailLine = 0;

        bool checkSave();
        void saveDefaults(void);
        // "Untitled", "Untitled 2", ...: two new editors are told apart
        // in their tabs, the Window menu and by the assistant
        int m_untitled = 0;
        void setup(bool autoLoad);
        void updateToolbar();
        void labelToolbarButtons();
        QToolBar *m_worksheetToolbar = nullptr;
        QAction *m_afterExplain = nullptr;
        // Flow: a stretch, and Commit with Rollback as one item, so that
        // the two stay or go into the overflow together, before the rest
        QAction *m_afterRollback = nullptr;
        QAction *m_flowSpacer = nullptr, *m_flowPair = nullptr;
        QToolButton *m_flowCommit = nullptr, *m_flowRollback = nullptr;
        // the row's overflow menu lists the pair's own two actions while
        // the pair is off the row (Qt leaves a widget item out of it)
        void watchOverflow(QMenu *menu);
        QAction *m_focusAction = nullptr;
        bool m_flowToolbar = false;

        void insertStatement(const QString &);

        void createActions();

        // Imitate something like "create or replace" syntax for MySQL
        void mySQLBeforeCreate(QString &chk);

        void addLog(const QString &result, const QString &statement = QString());
        /** A piece of a script's output, into the Script Output tab. */
        void scriptSay(const QString &text);
        /** The refusal of a cut where a statement has no written end above a
         *  block or routine (Statement::unitBelow); empty for none. firstLine:
         *  the editor line (from 0) the text began on */
        QString unended(const QList<toScriptSplit::Statement> &statements, int firstLine);
        /** The rows the grid holds of the query that ended a script, as text. */
        void scriptSayGrid();

        void queryStarted(const toSyntaxAnalyzer::statement &stat);
        void lockConnection();
        void unlockConnection();
        /** The tab shows the schema its session is in after a statement. */
        void followSession();
        bool checkUnlockConnection();

        toWorksheetText   *Editor = nullptr;
        toTabWidget       *ResultTab;
        toResultTableView *Result;
        toResultPlanExplain *Plan;
        QWidget           *CurrentTab;
        toSyntaxAnalyzer::statement m_lastQuery; // query is saved in order to reexecute it periodically ("refresh")
        QDateTime m_lastQueryAt;
        // the same as it was written, before values took the place of &name: what is run again or saved
        toSyntaxAnalyzer::statement m_lastAsked;
        bool lastOnlyReads();
        toResultItem      *Resources;
        toResultStats     *Statistics;
#ifdef TORA_EXPERIMENTAL
        toResultBar       *WaitChart;
        toResultBar       *IOChart;
#endif
        toListView        *Logging;
        toOutputWidget    *Output;
        QPlainTextEdit    *ScriptOutput;    // what the statements of Run Script gave, as text

        //! Re-set EditSplitter sizes with settings.
        QList<int>        EditSplitterSizes;
        QSplitter         *EditSplitter;
        QSplitter         *ResourceSplitter;
        toResultTableView *LongOps;
        toTreeWidgetItem  *LastLogItem;
        QWidget           *StatTab;
        //! Used only for DESC/DESCRIBE sql statements
        toResultCols      *Columns;
        toRefreshCombo    *Refresh;
        QLabel            *Started;
        toResultSchema    *Schema;
        toResultModel     *ResultModel;
        int RefreshSeconds;
        QTimer RefreshTimer;

        toEditableMenu *SavedMenu;
        toEditableMenu *InsertSavedMenu;

        bool m_FirstDataReceived;
        QElapsedTimer Time;     // Timer used for query run duration (See QLabel *Started, slotPoll())
        QTimer Poll;	// Periodically refresh duration timer "Started"

        QWidget *Current;
        QPointer<QProgressDialog> m_scriptProgress; // Run Script's, while it runs
        mutable bool m_transactionSeen = false;     // what hasTransaction() last learned of the session
        QStringList m_sessionIds;                   // of LockedConnection, read when it was taken
        QLabel *KeepsSession = nullptr;             // "keeps its session", shown while the tab does
        QAction *KeepsSessionShown = nullptr;       // its place in the toolbar
        /** The tab keeps its session from now on, as "Lock connection" does:
         * the statement about to run changes the session's state. */
        void keepSession(const QString &sql);
        void showKept();
        QString m_workSql;                          // the statement started last
        /** Substitution variables of this tab: what DEFINE and "&&name" gave a value, SET DEFINE */
        toSubstitution::State m_substitution;
    public:
        /** The substitution variables of this tab as a statement run now would meet them; off where none are replaced */
        toSubstitution::State substitutionState() const;
    private:
        /** Hides the progress window of a running script for a question; true: there is one to show again */
        bool scriptProgressAside();
        /** Carries out a command of the substitution (SET DEFINE, DEFINE, UNDEFINE, ACCEPT); false: the text is none */
        bool substitutionCommand(toSyntaxAnalyzer::statement const&, execTypeEnum);
        /** Replaces the statement's "&name" variables, asking for those without a value; false: the user backed out */
        bool substitute(toSyntaxAnalyzer::statement &, execTypeEnum);
        bool m_scriptStopsAtError = false;          // several selected statements run: the first that fails ends it
        std::map<int, QWidget *> History;
        int LastID;

        QMenu *ToolMenu;

        QAction *commitAct, *rollbackAct;
        QAction *parseAct, *lockConnectionAct, *outputAct, *executeAct, *executeStepAct,
                *executeAllAct,
                *refreshAct, *describeAct, *describeActNew, *explainAct, *stopAct, *eraseAct,
                *statisticAct, *previousAct, *nextAct, *saveLastAct, *askErrorAct,
                *resultsPaneAct, *debugAct = nullptr;
        /** The block, as given (selection or statement at the cursor), handed to the debugger */
        void debugText(const QString &text);
        /** Debug is offered on an Oracle connection with the debugger on, and lit on a block or CALL */
        void updateDebugAct();
        QTimer m_debugCheck;
        // the statement that failed last, and what the database said
        QString m_failedSql, m_failedWith;

        friend class toWorksheetTrace;
        friend class toSmokeTest;
        void newTraceTab();
        toWorksheetTrace *Trace = nullptr;
        QWeakPointer<toConnectionSubLoan> assistantUse;
        QSharedPointer<toConnectionSubLoan> LockedConnection;
        bool DiscardedAtClose = false;
        bool m_resultOfScript = false;  // slotFirstResult() is told of a script's statement or a local command
        QString autoCommit();
        bool m_autoCommitWaits = false; // "auto commit" runs when the result being read is complete
        // Commit or Rollback pressed while the rows were read: runs once when
        // the statement has run to its end, else is dropped and said
        enum class EndAsked { None, Commit, Rollback };
        EndAsked m_endWaits = EndAsked::None;
        bool m_endEvenIfUndone = false;   // asked together with Cancel and Undo
        bool m_fetchChanges = false;      // the statement whose rows are read changes rows
        // The Messages row of the statement whose rows are still read: what
        // it came to is not known when its first rows show, so the row and
        // the status line follow it to its end.
        toTreeWidgetItem *m_fetchLogItem = nullptr;
        // the Messages row of the statement whose result the grid has
        toTreeWidgetItem *m_resultLogItem = nullptr;
        // says again that a statement waits for a choice, once another message has left the line
        QTimer *m_waitsSaid = nullptr;
        // what this tab last told of its statement in the status line
        QString m_fetchSaid;
        QString m_fetchSql;
        QString fetchWords() const;
        void followFetch(void);
        QString m_unlockNote;             // said above the question about uncommitted changes
        /** Commit or Rollback while the result's rows are read: remembered
         * (or, while a choice waits, asked together with it). True when
         * taken care of here. */
        bool endWhenFetched(EndAsked asked);
        bool m_autoCommitted = false;   // the statement run for the assistant was committed by "auto commit"
        bool Closing = false;
        // waits for the outcome of a statement run for the assistant
        std::function<void(bool, const QString &)> m_assistantDone;
        bool lockConnectionActClicked;
        // the statement the user last ran from the text, and which text that was
        int TextRevision = 0, RanAtRevision = -1;
        QString RanSql;

        /** Tell the buttons of this worksheet and the main window whether
         * the session has changes to commit */
        void setNeedCommit(bool needCommit);
};


class toWorksheetSetting
    : public QWidget
    , public Ui::toWorksheetSetupUI
    , public toSettingTab
{
        Q_OBJECT;
        toTool *Tool;

    public:
        toWorksheetSetting(toTool *tool, QWidget* parent = 0, const char* name = 0);

        virtual void saveSetting(void);

    public slots:
        void slotChooseFile(void);
};

