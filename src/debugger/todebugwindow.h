// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#pragma once

#include <QtCore/QJsonObject>
#include "debugger/todebugtypes.h"
#include "widgets/totoolwidget.h"

#include <QKeySequence>
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QPoint>
#include <QtCore/QTimer>

#include <functional>

class QAction;
class QLabel;
class QPlainTextEdit;
class QCheckBox;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;
class toDebugSession;
class toDebugText;

/** The PL/SQL Debugger: a tool window of its own, one per connection.
 * (docs/DEBUGGER-PLAN.md, "Interface")
 *
 * The source of each unit the run reaches is shown read-only, with the
 * breakpoint margin and the current line; below are the Stack, Variables,
 * Watches, Breakpoints and Output. Every database call is made off the UI
 * thread: by the session's engine, or by a short-lived thread for reading
 * source and parameters. While a request is out, the stepping actions are
 * off and the status line counts the seconds; Stop is on while a run exists.
 */
class toDebugger : public toToolWidget
{
    Q_OBJECT

public:
    toDebugger(QWidget *parent, toConnection &connection);
    /** Preferences, Global: "Enable PL/SQL debugger", on by
     * default. Off, nothing of the debugger is offered: its tool, Debug in
     * the PL/SQL Editor and the Schema Browser, its Preferences page.
     */
    static bool enabled();
    /** Preferences, PL/SQL Debugger: halt where an exception is raised, and the errors that never halt */
    static bool breakOnExceptions();
    /** The keys of the debugger window, each with what it does, in the
     * toolbar's order. They act only while the keyboard is in the debugger
     * window: the SQL editors use some of them for other things.
     */
    struct Key
    {
        const char *action;  // the action's object name
        QString does;
        QKeySequence key;
    };
    static QList<Key> keys();
    static QList<int> ignoredErrors();
    ~toDebugger() override;

    /** Opens the unit (PROCEDURE, FUNCTION, PACKAGE, PACKAGE BODY, TYPE BODY,
     * TRIGGER) and asks how to call the routine: the unit itself, or one of
     * the package's (named; empty: the user chooses one). Before that it
     * checks the unit was compiled with debug information and offers to
     * compile it so.
     */
    void debug(const toDebugUnit &unit, const QString &routine, int line = 0, bool checkDebugInfo = true);

    /** Asks the user before the unit is compiled with debug information,
     * naming what that changes for other sessions. text: the source to
     * compile (the PL/SQL Editor's, not yet in the database), or empty for
     * the stored one. Returns false if the user said no.
     */
    static bool askCompileForDebug(QWidget *parent, toConnection &connection, const toDebugUnit &unit, bool editorText, const QStringList &dependents);

    /** What depends on the unit (named in that question), read off the UI
     * thread; then() is called in the context's thread
     */
    static void readDependents(QObject *context, toConnection &connection, const toDebugUnit &unit, std::function<void(const QStringList &)> then);

    /** The PL/SQL Debugger of the connection, made if there is none; null
     * if one cannot be made (the connection is not the current one)
     */
    static toDebugger *of(toConnection &connection);

    bool canHandle(const toConnection &) override
    {
        return false;
    }

    /** Runs a PL/SQL block of the SQL Editor (docs/DEBUG-FROM-EDITOR.md):
     * call.source is the block as it runs, call.text the same in the bind
     * form, call.values and call.schema given. It looks up the stored
     * routines the block calls, offers to compile those without debug
     * information, and runs the block once with a temporary breakpoint on
     * each routine's header. What happens is said in the window.
     * False, with the reason in the status line, while another run is being
     * prepared or is under way.
     */
    bool debugBlock(const toDebugCall &call);

    /** For tests: the entry points of the block run being prepared or under way */
    QList<toDebugEntry> entries() const
    {
        return m_entries;
    }

    /** For tests: runs the call as Run does once the parameters are given */
    bool start(const toDebugCall &call, QString *why = nullptr);

    /** What the window shows, as text: status, engine, where the code is,
     * stack, variables, watches, breakpoints (the halts on entry among
     * them) and the output. For the assistant, which reads no pictures of it. */
    QJsonObject state() const;
    /** Sets (on) or takes away a breakpoint on a line of a unit. The unit's
     * type may be left empty for a unit whose source the window has loaded.
     * @return why not, or empty */
    QString breakpointAt(toDebugUnit unit, int line, bool on);
    /** Switches this run's halts on entry on or off. @return how many there are */
    int entryHalts(bool on);
    /** For tests: the session in use */
    toDebugSession *session() const
    {
        return m_session;
    }

public slots:
    void slotWindowActivated(toToolWidget *widget) override;

protected:
    void closeEvent(QCloseEvent *event) override;
    /** A value's tooltip over a name in the source while halted */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void makeActions();
    void makeSession();
        void showEngine();
    void updateActions();
    void tick();
    void setStatus(const QString &text);

    void run();
    void stopRun();
    void pauseRun();
    void testDebugging();
    /** A new session on the engine the settings say, with the breakpoints of the old one */
    void remakeSession();
    /** The database could not connect back: the same call again on DBMS_DEBUG */
    void fallBack(const toDebugOutcome &outcome);
    void toggleBreakpointAtCursor();
    void addErrorBreakpoint();
    QString routineAtCursor() const;
    void restoreBreakpoints(const QList<toDebugBreakpoint> &kept);
    static QHash<QString, QList<toDebugBreakpoint>> &keptBreakpoints();
    void runToCursor();
    void addWatch();

    toDebugText *editorFor(const toDebugUnit &unit, bool show);
    void loadSource(const toDebugUnit &unit, std::function<void()> then = {});
    void showLine(const toDebugUnit &unit, int line);
    void clearCurrentLine();
    void editorClicked(const toDebugUnit &unit, int line);
    void markBreakpoints();
    void fillBreakpointList();

    /** Requests that read, one after the other when the target halts */
    void readAfterHalt();
    void nextRead();
    void readDone();

    /** One run is prepared at a time: its number, kept by each step that
     *  waits for an answer; a step whose run is no longer the one being
     *  prepared does nothing. False, said in the status line: taken. */
    bool beginLaunch();
    void endLaunch();
    bool launchCurrent(int launch) const
    {
        return m_launching && launch == m_launch;
    }
    /** The block's routines looked up again; asked: the compile question was answered */
    void planBlock(const toDebugCall &call, int launch, bool asked);
    void startBlock(const toDebugCall &call, const QList<toDebugEntry> &entries);
    /** The temporary breakpoints of m_entries set, or taken away */
    void armEntries();
    void disarmEntries();

    void halted(const toDebugStop &stop);
    void ended(const toDebugOutcome &outcome);
    void showStack(const QList<toDebugFrame> &frames);
    void showVariables(int frame, const QList<toDebugValue> &values);
    void showChildren(qint64 variable, const QList<toDebugValue> &values);
    void showEvaluated(int frame, const QString &name, const toDebugValue &value);
    void showValueSet(qint64 variable, const toDebugValue &value);
    void frameChosen();
    void variableExpanded(QTreeWidgetItem *item);
    void variableActivated(QTreeWidgetItem *item, int column);
    QTreeWidgetItem *valueItem(const toDebugValue &value, QTreeWidgetItem *into, QTreeWidget *tree);

    toDebugSession *m_session = nullptr;
    toDebugUnit m_unit;       // what the window was opened for
    QString m_routine;
    QString m_handled;  // "ORA-01476 handled at line 8": said with the next halt or end
    bool m_outputNoted = false;  // this run's Output says when DBMS_OUTPUT is shown (JDWP: at the end)
    bool m_routineGiven = false;  // m_routine was named by Debug (editor, browser) or the chooser for the next Run
    QMap<QString, QString> m_resultNames;

    QTabWidget *m_editors = nullptr;
    QMap<QString, toDebugText *> m_editorOf;  // by owner.name.type
    toDebugText *m_current = nullptr;          // the editor holding the current line
    QTreeWidget *m_stack = nullptr;
    QTreeWidget *m_variables = nullptr;
    QTreeWidget *m_watches = nullptr;
    QTreeWidget *m_breakpoints = nullptr;
    QPlainTextEdit *m_output = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QCheckBox *m_logOn = nullptr;
    QTabWidget *m_panes = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_engine = nullptr;

    QAction *m_runAct = nullptr;
    QAction *m_stepIntoAct = nullptr;
    QAction *m_stepOverAct = nullptr;
    QAction *m_stepOutAct = nullptr;
    QAction *m_resumeAct = nullptr;
    QAction *m_runToCursorAct = nullptr;
    QAction *m_stopAct = nullptr;
    QAction *m_pauseAct = nullptr;
    QAction *m_breakExceptionsAct = nullptr;
    QAction *m_testAct = nullptr;
    bool m_jdwp = false;     // the session's engine
    bool m_dbmsChosen = false;  // the user took DBMS_DEBUG after a debug connection was lost; until Test Debugging
    /** The debug connection went away while the call ran: said, and DBMS_DEBUG offered for a run the user starts */
    void lostWhileRunning(const toDebugOutcome &outcome);
    QString m_callback;      // where that engine tells the database to connect to
    /** The settings name another engine or address than the idle session was made with */
    bool sessionOutdated() const;
    toDebugCall m_lastCall;  // what the run in progress was started with
    int m_launch = 0;
    bool m_launching = false;  // a run is being prepared: lookups, questions, compiles
    bool m_blockMode = false;  // the window debugs a block of the SQL Editor, not a routine
    toDebugCall m_blockCall;
    QList<toDebugEntry> m_entries;       // where that block's run halts on entry
    QMap<int, toDebugEntry> m_temporary;  // the temporary breakpoints set for them, by id
    bool m_haltedThisRun = false;
    QAction *m_breakpointAct = nullptr;
    QAction *m_watchAct = nullptr;
    QAction *m_commitAct = nullptr;
    QAction *m_rollbackAct = nullptr;
    bool m_uncommitted = false;  // the last run left a transaction open in the debugged session
    bool m_closeAfter = false;   // close when the commit asked for at closing is done

    QTimer m_tick;
    QList<toDebugFrame> m_frames;
    int m_frame = 0;
    QList<std::function<bool()>> m_reads;  // the reads still to make at this halt
    QString m_readingNow;
    QMap<qint64, QTreeWidgetItem *> m_valueItems;
    QString m_lastStatus;
    QString m_hoverName;   // asked for by a tooltip, answered by evaluated
    QPoint m_hoverAt;
};
