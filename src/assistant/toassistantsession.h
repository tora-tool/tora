// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QPair>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include "assistant/toassistantloss.h"
#include "assistant/toassistantmcp.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QSharedPointer>

#include <memory>

class QDialog;
class QMessageBox;
class QWidget;
class toConnection;
class toConnectionOptions;
class toConnectionSubLoan;
class toWorksheet;

/** What the user said a connection is - development, test or production -
 * kept in the settings for the user and database of the connection, and
 * where the agent works. What the user has not said is not known, and is
 * held to the rules of production until they say.
 *
 * The type is the one thing TOra itself holds an agent to (see
 * toassistanttools.h): everything else about asking the user is the
 * agent's own permission mode.
 */
struct toAssistantPermissions
{
    /** toAssistantContext::ConnectionType: what the user said this connection is */
    int type = toAssistantContext::Production;
    /** Whether the user said it. As long as they have not, type is Production */
    bool known = false;

    bool production() const
    {
        return type == toAssistantContext::Production;
    }
    /** Why TOra asks, for a sentence that names the connection before it */
    QString whyProduction() const;
    /** The folder the agent works in: its files, and TOra's briefing for it */
    static QString projectFolder();
    static void setProjectFolder(const QString &folder);

    static toAssistantPermissions of(const toConnection &connection);
    /** The same for a login that is not connected, as the connection dialog has it */
    static toAssistantPermissions of(const toConnectionOptions &login);
    void store(const toConnection &connection) const;
    void store(const toConnectionOptions &login) const;

    /** A production database stays one until the user says otherwise twice:
     *  asked before its type is set to a lower one */
    static bool mayLower(QWidget *parent, const QString &connection, int type);

    /** The assistant asks for the type of a connection once: whether it has */
    static bool asked(const toConnection &connection);
    static void noteAsked(const toConnection &connection);

    Q_DECLARE_TR_FUNCTIONS(toAssistantPermissions)
};

/** What the assistant's tools work on while the dock runs an agent for a
 * connection: a session of the database of its own, the active worksheet
 * of that connection, and the MCP server the agent reaches the tools
 * through.
 *
 * The session is not the worksheet's: what a tool does there - EXPLAIN
 * PLAN writes its rows and rolls them back - cannot touch a transaction of
 * the user. Statements run one after the other.
 */
class toAssistantSession : public QObject, public toAssistantContext, public toAssistantToolWatcher
{
        Q_OBJECT;
    public:
        toAssistantSession(toConnection &connection, QObject *parent);
        ~toAssistantSession();

        /** The connection the tools work on now */
        toConnection &connection() const
        {
            return *m_connection;
        }
        /** Go over to another connection: that of the tab the user has
         * brought to the front. What is under way finishes where it began;
         * the switch is made after it. The agent is told at its next call:
         * that call is refused until it has read get_context. */
        void follow(toConnection &connection);

        /** The agent is stopped. Questions still open are taken back, what
         * runs is canceled and nobody is told anything more. The session
         * deletes itself: at once when the connection is closing (now), but
         * never before the code that waits for a question has returned. */
        void end(bool now = false);
        /** The turn is stopped: what the agent asks is answered with no.
         * @param all the user's own question about Undo as well */
        void withdrawQuestions(bool all = false);

        /** Start the MCP server. False if that failed; error() says why. */
        bool listen();
        QString socketName() const;
        QString error() const;

        // toAssistantContext
        void run(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                 int maxRows, std::function<void(const Rows &)> done) override;
        QString currentSchema() const override;
        Dialect dialect() const override;
        int textModes() const override;
        QString commitsInside(const QString &sql) const;
        /** "Oracle", "MySQL" or "PostgreSQL", for what the user is told */
        QString databaseKind() const;
        bool mariaDb() const override;
        QString lastStatement() const override;
        QList<Control> controls(int maxRows) override;
        QString setControl(const QString &id, const QString &value) override;
        QJsonObject readPanel(const QString &name) override;
        int connectionTypeNow() override;
        QJsonObject debuggerState() override;
        QString debuggerBreakpoint(const QString &owner, const QString &unit, const QString &type, int line, bool on, bool entry) override;
        QString editorStatement() const override;
        QString editorText() const override;
        QString editorSelection() const override;
        toSubstitution::State editorSubstitution() const override;
        QString connectionLabel() const override;
        Placed proposeSql(const QString &sql, const QString &note) override;
        void whenFree(std::function<void()> run, std::function<void(const QString &)> refuse) override;
        void runQuery(const QString &sql, int maxRows, int timeoutSeconds, std::function<void(const Rows &)> done) override;
        void runPlan(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                     int maxRows, std::function<void(const Rows &)> done) override;
        Situation situation() const override;
        void endSession(const QString &id, std::function<void(const QJsonObject &)> done) override;
        bool openTab(const QString &text) override;
        QString openTabOn(const QString &connection, const QString &text) override;
        void ownTab(class toWorksheet *sheet);
        QString openFile(const QString &path, QString &opened, int &lines) override;
        Placed writeEditor(const QString &text, WriteMode mode) override;
        QString saveEditor(const QString &path, QString &saved) override;
        void compile(const QString &sql, const Unit &unit, std::function<void(const Compiled &)> done) override;
        void runScript(const QStringList &statements, const QString &reason, std::function<void(const Script &)> done) override;

        /** Put back the source the object last compiled had before; the user is asked.
         * @return what was done, or why nothing, for the user */
        QList<GuiAction> guiActions() override;
        void triggerAction(const QString &id, const QStringList &runs, bool ask, std::function<void(const Triggered &)> done) override;
        QString programVersion() const override;
        void triggerSettled(const QString &id, const QStringList &runs, bool ask, const QList<toAssistantLoss::Loss> &losses,
                            std::function<void(const Triggered &)> done);
        Grid readResults(int maxRows, const QString &name = QString()) override;
        Dialog readDialog() override;
        QString screenshot(const QString &what, const QString &path, QString &saved, int &width, int &height) override;
        QString pressDialogButton(const QString &button) override;
        void whenPressSettled(bool closesTab, std::function<void()> then) override;
        QString exportResults(const QString &format, const QString &path, QString &saved, QString &notes, QString &partial) override;
        void importCall(const QString &what, const QJsonObject &input, std::function<void(const QJsonObject &)> done) override;
        void editGridRow(const QJsonObject &input, std::function<void(const QJsonObject &)> done) override;
        IndexStatus indexStatus() const override;
        void refreshIndex(bool full, std::function<void(const QString &result, bool ok)> done) override;
        void addIndexSchema(const QString &schema, std::function<void(const QString &result, bool ok)> done) override;

        void undoLastCompile(std::function<void(const QString &)> done);
        bool canUndoCompile() const;
        void runWithConsent(const QString &sql, int kind, const QString &reason, std::function<void(const Outcome &)> done) override;
        bool sampleRowsAllowed() const override;
        bool hasTransaction() const override;
        bool userHasUncommitted() const override;
        UserStatement userStatement() const override;
        const toMetadataIndex *index() const override;

        // toAssistantToolWatcher
        std::shared_ptr<void> stay() override;
        QJsonObject intercept(const QString &name) override;
        QJsonObject amend(const QString &name, const QJsonObject &result) override;
        void toolCalled(const QString &name, const QJsonObject &input) override;
        void toolAnswered(const QString &name, const QJsonObject &result, bool failed) override;

    private:
        // calls that are in the log and not answered yet, by tool, in their order
        QHash<QString, QList<int>> m_logged;
        /** Where the user was typing in the Assistant panel when a tool was called */
        QPointer<QWidget> m_typedIn;
        void keepTyping();
        // while a tool works and a moment after: the keyboard is given back the
        // instant something takes it, unless the user clicked elsewhere
        int m_toolsAtWork = 0;
        qint64 m_guardUntil = 0;
        bool m_clickedSince = false;
        bool m_guarding = false;

    public:

    signals:
        /** For a line in the dock: what the agent has TOra do */
        void activity(const QString &text);
        /** The tools work on another connection now */
        void connectionChanged(const QString &description, int type);
        /** The connection the tools work on is closing */
        void connectionClosing();

    private:
        struct Job
        {
            QString sql;
            QStringList values;
            int maxRows = 0;
            int timeoutSeconds = 0; // 0: none
            // the session to run it in; null: the assistant's own
            QSharedPointer<toConnectionSubLoan> loan;
            // the last job of a script
            bool scriptEnd = false;
            // reads the output of a script's statement (and reports it): run even after a failure
            bool output = false;
            // set by a job before this one: when it says so, this one is
            // not run at all, and is told so (its done() gets a failure)
            std::shared_ptr<bool> unless;
            // changes a setting of the session: from before it is sent the
            // session counts as altered, and is closed instead of lent again
            bool alters = false;
            // the text is the agent's: one statement, by the server's reading
            bool one = false;
            // the session is the assistant's own: the texts of the warnings
            // the server gave are read behind the statement, before its result is told
            bool remarkTexts = false;
            std::function<void(const Rows &)> done;
        };
        void next();
        /** Sends the agent's query so that it can change nothing: in a
         *  read-only transaction that is rolled back; plan on Oracle, with
         *  commits inside functions refused and nothing rolled back */
        void guarded(Job query, bool plan, std::function<void(const Rows &)> done);
        void dropWork();
        /** Ask the user. False: the session ended meanwhile, or its
         * connection closed; then there is nobody to answer and nothing of
         * the connection may be touched.
         * @param agents asked for the agent, not for the user's own doing */
        bool askUser(QMessageBox &box, bool agents = true);
        // ---- what could be lost for good, on Development and Test

        /** What of these statements could be lost, for then(): at once, or
         *  when the database has said what only it knows. Nothing on
         *  Production, where every change is asked about anyway.
         * @param autoCommit they run where the user's "auto commit" commits */
        void findLosses(const QStringList &statements, bool autoCommit, std::function<void(const QList<toAssistantLoss::Loss> &)> then);
        void lookUp(const QList<toAssistantLoss::Wanted> &wanted, std::function<void(const toAssistantLoss::Answers &)> then);
        /** The engine of a table of MySQL or MariaDB that has no transactions,
         *  or why that is not known; empty where Rollback works, and on Production */
        void findEngine(const QString &schema, const QString &table, std::function<void(const QString &)> then);
        enum Answered { Agreed, Declined, NobodyThere };
        struct LossQuestion
        {
            QString title, text;     // of the box; both plain
            QString before;          // HTML above what could be lost
            QStringList statements;
            QList<toAssistantLoss::Loss> losses;
            QString reason, after;   // plain
            QString yes, no, waiting;
            bool shown = false;      // the statements are in before already
        };
        Answered askLosses(const LossQuestion &question, QWidget *parent);
        void runJudged(const QString &sql, int kind, const QString &reason, const QList<toAssistantLoss::Loss> &losses, std::function<void(const Outcome &)> done);
        void runScriptJudged(const QStringList &statements, const QString &reason, const QList<toAssistantLoss::Loss> &losses,
                             std::function<void(const Script &)> done);
        void editGridRowJudged(const QJsonObject &input, const QString &lost, std::function<void(const QJsonObject &)> done);
        void loadJudged(bool goodRowsOnly, const QString &lost, class toImportData *shown, std::function<void(const QJsonObject &)> done);

        void releaseOwnSession();
        toWorksheet *worksheet() const;
        class toPLSQLEditor *plsqlEditor() const;

        void connectTo(toConnection &connection);
        void switchNow();
        bool busy() const;
        QString rowBeingTyped() const;
        /** The user types now, somewhere that is not the assistant's own panel. */
        static bool userTypes();
        /** Why the text of this SQL Editor is not to be added to now, or empty. */
        QString notBelow(toWorksheet *sheet, QString &end) const;
        /** The statement, below the text of this SQL Editor. */
        void placeBelow(toWorksheet *sheet, const QString &sql, const QString &note, const QString &end);

        toConnection *m_connection;
        // the connection to go over to once what runs now is done
        QPointer<toConnection> m_following;
        QMetaObject::Connection m_closingWatch;
        // set at a switch, cleared when the agent has read get_context: what it is told
        QJsonObject m_changed;
        QJsonObject m_toldInContext; // a change of connection get_context is to report
        toAssistantMcpServer m_server;
        QSharedPointer<toConnectionSubLoan> m_loan;
        // a statement of the agent's has changed the state of m_loan's session
        bool m_loanChanged = false;
        QList<Job> m_jobs;
        bool m_running = false;
        // objects the user has agreed to have compiled, on a test connection: once for the session
        QStringList m_agreed;
        // the files this assistant wrote, as it left them: to replace one of
        // these again is not asked about
        QHash<QString, QPair<QDateTime, qint64>> m_written;
        /** Asks the user before a file that is there is replaced. @return why not, or empty */
        QString mayReplace(const QString &target);
        void wrote(const QString &target);
        // the last compile: what it replaced, to put back, and where
        Unit m_lastUnit;
        QPointer<toConnection> m_lastUnitConnection;
        // the connection is going, or the session has ended: nothing more is run
        bool m_closing = false;
        bool m_ended = false;
        // how many wait on the stack for a tool or a question to return
        int m_stays = 0;
        struct Question
        {
            QPointer<QDialog> box;
            bool agents;
        };
        QList<Question> m_questions; // open now, the last on top
        // the last statement of a script run in the worksheet's session
        QString m_lastScriptStatement;
        QDateTime m_lastScriptAt;
        QString m_lastPrevious;
        // the saved sources of the INSTEAD OF triggers of the view compiled last: Oracle drops them with the view it replaces
        QStringList m_lastTriggers;
        // why the last compile has no copy to put back; empty when it has one or replaced nothing
        QString m_lastNoCopy;
        // the source the last compile left in the database, read back behind it; known: it could be read
        QString m_lastAfter;
        bool m_lastAfterKnown = false;
        // counts the compiles: an undo that waited behind one is not for its unit
        quint64 m_lastCompile = 0;
        struct Held
        {
            bool known = true;
            QString text;
        };
        QList<Job> heldNow(const Unit &unit, const std::shared_ptr<Held> &into, const std::shared_ptr<bool> &unless = {});
        // set while a script runs: true once a statement of it has failed
        std::shared_ptr<bool> m_stopScriptAt;
};
