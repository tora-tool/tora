// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toqueryremarks.h"
#include "core/tosubstitution.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>

class toMetadataIndex;

/* The tools of the AI assistant.
 *
 * An agent that assists in TOra sees the database through these tools and
 * through nothing else. Most are lookups: code here with statements that are
 * fixed, where what the agent supplies are names and numbers, which are
 * bound, never text that becomes part of a statement. explain_plan explains
 * the statement the user has in the editor, and sample_rows reads from a
 * table whose name has been checked letter by letter.
 *
 * Whether the user is asked before a tool runs is the business of the
 * agent and its own permission modes: each tool says what it does to the
 * world (toAssistantTool::Effect), and TOra adds no switches of its own.
 * One thing TOra holds to whatever the agent's mode: the type of the
 * connection. On a Production connection every change goes through a
 * dialog of TOra's; on a Test connection a compile asks once for each
 * object; and on Test and Development TOra asks before what could lose
 * data or code for good, and only then (toassistantloss.h).
 *
 * The tools that take SQL the agent wrote, each with its own guard:
 * - run_query runs one query, and only a query (see classify), in a
 *   transaction that is read only;
 * - execute_statement, run_script and compile_object change the database,
 *   under the ceiling above; nothing is committed for the user, and COMMIT
 *   and ROLLBACK are never run;
 * - write_editor puts code into the editor and runs nothing.
 *
 * No statement here reads AWR, ASH or the DBA_HIST views, which need the
 * Diagnostics or Tuning Pack of Oracle; tests/assistanttoolstest.cpp checks
 * that, and that the tools are exactly those of the list it holds.
 *
 * The tools do not know toConnection or the editor. They ask for what they
 * need through toAssistantContext, so that a test can stand in for the
 * database.
 */

/** A statement a tool may run */
struct toAssistantStatement
{
    const char *id;
    const char *sql;
    /** Names for the columns of its result, separated by spaces, as the tool's result gives them */
    const char *columns;
    /** Changes something: only the statements around EXPLAIN PLAN do, in a transaction that is rolled back */
    bool writes;
    /** Takes a statement of the editor into its text: sent as one statement, by the server's own reading */
    bool one = false;
};

/** What a tool needs of its surroundings */
class toAssistantContext
{
    public:
        virtual ~toAssistantContext() {}

        struct Rows
        {
            bool ok = true;
            /** The error of the database, with its ORA number, if not ok */
            QString error;
            QList<QStringList> rows;
            /** There were more rows than asked for */
            bool truncated = false;
            /** The names of the columns, where the statement is not one of the tools' own */
            QStringList columns;
            /** Rows a statement that is no query changed; -1 if not known */
            qint64 processed = -1;
            /** What the database said of a statement that worked: warnings,
             *  or Oracle's "success with compilation error" */
            toQueryRemarks remarks;
        };

        /** The kind of database: what SQL it takes and where its dictionary is */
        enum Dialect { Oracle, MySql, Postgres };
        virtual Dialect dialect() const
        {
            return Oracle;
        }
        /** How the session that runs the editor's statements reads text:
         *  toScriptSplit::TextMode flags (MySQL's sql_mode) */
        virtual int textModes() const
        {
            return 0;
        }
        /** MySql: the server is MariaDB, where some statements differ */
        virtual bool mariaDb() const
        {
            return false;
        }

        /** How much a connection is trusted: what the user said it is */
        enum ConnectionType { Development, Test, Production };

        /** An editor tab */
        struct Tab
        {
            QString title, file;
            /** "SQL Editor" or "PL/SQL Editor": write_editor and the like work on the first only */
            QString kind;
            bool current = false, modified = false;
            int lines = 0;
        };
        /** Where the user is, for get_context */
        struct Situation
        {
            QString connection, user, schema;
            QString connectionName;   // what the user calls the connection, empty when unnamed
            /** The kind of database and its version, as "Oracle 23.26" or "MySQL 8.4.13" */
            QString database;
            int type = Development;
            bool typeKnown = true;   // whether the user said the type; until then it is Production
            bool web = false, shell = false;
            QList<Tab> tabs;
            /** The tool in front, by its window title; it need not be an editor */
            QString front;
            QString selection;
            bool uncommitted = false;
            /** The tools that hold it, by their titles */
            QStringList uncommittedIn;
            /** The tools with a row changed in a grid and not posted: not in the database yet */
            QStringList editedIn;
            /** The folder the agent's own file tools work in */
            QString projectFolder;
        };
        virtual Situation situation() const
        {
            return Situation();
        }

        /** Open a new editor tab on the connection with this text. False if that was not possible. */
        virtual bool openTab(const QString &text)
        {
            Q_UNUSED(text);
            return false;
        }
        /** The same on another connection that is open in TOra, named as TOra
         * shows it. Empty if that was done, else why not. */
        virtual QString openTabOn(const QString &connection, const QString &text)
        {
            Q_UNUSED(connection);
            Q_UNUSED(text);
            return QString("not possible here");
        }
        /** Open a file of the project folder in a new editor tab, as File, Open File does. Empty if done, else why not. */
        virtual QString openFile(const QString &path, QString &opened, int &lines)
        {
            Q_UNUSED(path);
            Q_UNUSED(opened);
            Q_UNUSED(lines);
            return "not possible here";
        }
        /** What became of a text for an editor. */
        struct Placed
        {
            bool written = false;
            /** For the agent: where it went when not where it was meant to
             * go, or why it was not written. Empty: as asked, or no editor. */
            QString note;
        };
        /** Change the text of the active editor. Nothing is run. Not written
         * where there is no editor, or where the user is in it. */
        enum WriteMode { ReplaceAll, InsertAtCursor, ReplaceSelection };
        virtual Placed writeEditor(const QString &text, WriteMode mode)
        {
            Q_UNUSED(text);
            Q_UNUSED(mode);
            return Placed();
        }
        /** Before a tool that acts on the screen (toAssistantTool::screen):
         * @p run is called when the user is not typing, at once or when
         * they have stopped; @p refuse with the reason when it cannot be now. */
        virtual void whenFree(std::function<void()> run, std::function<void(const QString &)> refuse)
        {
            Q_UNUSED(refuse);
            run();
        }
        /** Save the text of the active editor to a file in the project folder.
         * @param path relative to that folder @return why not, or empty; the full path in "saved" */
        virtual QString saveEditor(const QString &path, QString &saved)
        {
            Q_UNUSED(path);
            Q_UNUSED(saved);
            return "files cannot be saved here";
        }

        /** The local index of the connection, for the user to be told of */
        struct IndexStatus
        {
            bool exists = false, busy = false;
            QStringList schemas;      // indexed in full
            QString ownSchema;        // always part of it
            QStringList extraSchemas; // those the user added
            QString built, checked;   // when, as ISO dates; empty if never
            qint64 bytes = 0;
        };
        virtual IndexStatus indexStatus() const
        {
            return IndexStatus();
        }
        /** Bring the index up to date with the database, or, if full, read
         * every schema of it anew; builds it if there is none.
         * @param done what was done, for the user; ok false if it could not be */
        virtual void refreshIndex(bool full, std::function<void(const QString &result, bool ok)> done)
        {
            Q_UNUSED(full);
            done("there is no local index here", false);
        }
        /** Add a schema to those the index holds, and read it */
        virtual void addIndexSchema(const QString &schema, std::function<void(const QString &result, bool ok)> done)
        {
            Q_UNUSED(schema);
            done("there is no local index here", false);
        }

        /** Something the user can do in TOra: an entry of a menu, a button of a toolbar */
        struct GuiAction
        {
            QString id;       // its name, for trigger_action
            QString path;     // where it is: "File", "Toolbar Connections", "Tool in front (SQL Editor)"
            QString text, tooltip, shortcut;
            bool enabled = true, checkable = false, checked = false;
        };
        /** Every action of the main window's menus and toolbars and of the tool in front */
        virtual QList<GuiAction> guiActions()
        {
            return QList<GuiAction>();
        }
        struct Triggered
        {
            bool done = false;
            bool declined = false; // by the user, on a production connection
            QString message;       // why not, if not done
            /** A dialog that has opened and waits for the user; empty if none */
            QString dialog;
            /** What TOra asked the user before doing it; empty if it did not ask */
            QString asked;
            /** What TOra's status line said while the action was carried out */
            QString said;
        };
        /** Do what the user would by choosing that action. Does not wait
         * for a dialog the action opens: it says that one is open.
         * @param runs for an action that executes what is in the editor: the
         * statements it will run, to be shown to the user where TOra asks
         * @param ask ask the user first whatever the type of the connection */
        /** The version of TOra the tools belong to, as About shows it */
        virtual QString programVersion() const { return QString(); }
        virtual void triggerAction(const QString &id, const QStringList &runs, bool ask, std::function<void(const Triggered &)> done)
        {
            Q_UNUSED(id);
            Q_UNUSED(runs);
            Q_UNUSED(ask);
            Triggered result;
            result.message = "TOra's actions cannot be reached here";
            done(result);
        }

        /** The grid of results that shows in the tool in front */
        struct Grid
        {
            bool ok = false;
            QString problem;
            QStringList columns;
            QList<QStringList> rows;
            /** Rows the grid has loaded; there may be more in the database */
            int loaded = 0;
            bool more = false;   // more rows than are given back, loaded or not
            bool unread = false; // the grid has rows of the database still to read
            /** The name of the grid read, and of the others that show: each by its first column */
            QString name;
            QStringList others;
        };
        /** A dialog of TOra that waits for an answer */
        struct Dialog
        {
            bool open = false;
            /** One of TOra's own questions about the agent (run this? allow that?): never the agent's to answer */
            bool gate = false;
            /** The question whether to save a tab that the agent opened and only the agent wrote in */
            bool ownTab = false;
            QString title, text;
            QStringList buttons;
        };
        virtual Dialog readDialog()
        {
            return Dialog();
        }
        /** Press a button of the open dialog. Empty if that was done, else why not. */
        virtual QString pressDialogButton(const QString &button)
        {
            Q_UNUSED(button);
            return "TOra's dialogs cannot be reached here";
        }
        /** Calls then when what the press leads to has happened: the dialog gone and, where the
         * press closes a tab, the tab gone too */
        virtual void whenPressSettled(bool closesTab, std::function<void()> then)
        {
            Q_UNUSED(closesTab);
            then();
        }
        /** A control of the tool in front that chooses what it shows: a
         *  drop-down, a set of tabs, a list of objects */
        struct Control
        {
            QString id;
            QString kind;      // "drop-down", "tabs" or "list"
            QString label;     // what it is: its tooltip, the column of a list
            QStringList options; // what may be chosen: the entries, the tabs, the first rows of a list
            QString current;   // what is chosen now
            bool enabled = true;
            bool more = false; // a list holds more rows than are given
        };
        virtual QList<Control> controls(int maxRows)
        {
            Q_UNUSED(maxRows);
            return QList<Control>();
        }
        /** Choose in a control as the user would: an entry of a drop-down, a
         *  tab, a row of a list. Empty if done, else why not. */
        virtual QString setControl(const QString &id, const QString &value)
        {
            Q_UNUSED(id);
            Q_UNUSED(value);
            return "TOra's controls cannot be reached here";
        }

        /** End a session of the database, by its id as the Sessions list gives it. The type of the
         *  connection and whose session it is decide whether the user is asked. */
        virtual void endSession(const QString &id, std::function<void(const QJsonObject &)> done)
        {
            Q_UNUSED(id);
            done(QJsonObject { { "error", "not possible here" } });
        }
        /** The type of the connection now: Development, Test or Production */
        virtual int connectionTypeNow()
        {
            return Production;
        }
        /** What the PL/SQL Debugger of the connection shows, as text; "error" in it if there is none. */
        virtual QJsonObject debuggerState()
        {
            return QJsonObject { { "error", "the PL/SQL Debugger cannot be reached here" } };
        }
        /** A breakpoint by unit and line, set or taken away; with `entry` the
         * halts on entry of this run, switched on or off. Empty if done. */
        virtual QString debuggerBreakpoint(const QString &owner, const QString &unit, const QString &type, int line, bool on, bool entry)
        {
            Q_UNUSED(owner); Q_UNUSED(unit); Q_UNUSED(type); Q_UNUSED(line); Q_UNUSED(on); Q_UNUSED(entry);
            return "the PL/SQL Debugger cannot be reached here";
        }

        /** What a panel of the window outside the tools shows, as text; "error" in it if not. */
        virtual QJsonObject readPanel(const QString &name)
        {
            Q_UNUSED(name);
            return QJsonObject { { "error", "TOra's panels cannot be reached here" } };
        }

        /** @param name the grid by its first column; the largest that shows if empty */
        virtual Grid readResults(int maxRows, const QString &name = QString())
        {
            Q_UNUSED(maxRows);
            Q_UNUSED(name);
            Grid grid;
            grid.problem = "there is no grid of results here";
            return grid;
        }
        /** A call of the assisted import (docs/ASSISTED-IMPORT-PLAN.md),
         * done by the import window and its session: what is "begin",
         * "add_file", "set_block", "profile", "test_step", "propose",
         * "pending", "apply", "query", "set_target" or "save". None of them approves
         * anything: that is the user's, in the window. The answer is the
         * tool's result, or { error }. */
        virtual void importCall(const QString &what, const QJsonObject &input, std::function<void(const QJsonObject &)> done)
        {
            Q_UNUSED(what);
            Q_UNUSED(input);
            done(QJsonObject { { "error", "there is no import window here" } });
        }
        /** Type into a row of the Data tab in front and post it, as the user
         *  would: never a commit. The answer is the tool's result, or { error }. */
        virtual void editGridRow(const QJsonObject &input, std::function<void(const QJsonObject &)> done)
        {
            Q_UNUSED(input);
            done(QJsonObject { { "error", "there is no Data tab here" } });
        }
        /** Write the grid of results to a file in the project folder.
         * @param format "csv" or "excel" @param path relative to that folder
         * @return why not, or empty; the full path in "saved", what was
         * changed to fit a sheet in "notes" */
        virtual QString exportResults(const QString &format, const QString &path, QString &saved, QString &notes, QString &partial)
        {
            Q_UNUSED(format);
            Q_UNUSED(path);
            Q_UNUSED(saved);
            Q_UNUSED(notes);
            return "results cannot be exported here";
        }

        /** A picture of TOra as it shows: its window, the tool in front or
         * the dialog that is open - of TOra's own widgets, never of the
         * screen. Written as a PNG into the project folder.
         * @param what "window", "tool" or "dialog" @param path relative to that folder
         * @return why not, or empty; the full path in "saved", the size in pixels in width and height */
        virtual QString screenshot(const QString &what, const QString &path, QString &saved, int &width, int &height)
        {
            Q_UNUSED(what);
            Q_UNUSED(path);
            Q_UNUSED(saved);
            Q_UNUSED(width);
            Q_UNUSED(height);
            return "TOra's window cannot be pictured here";
        }

        /** What a CREATE statement makes */
        struct Unit
        {
            QString type;  // as ALL_OBJECTS names it: "PACKAGE BODY"
            QString owner; // empty: the connected user
            QString name;
        };
        struct CompileError
        {
            int line = 0, position = 0;
            QString text;
            bool warning = false;
        };
        struct Compiled
        {
            /** The statement ran; whether the unit is valid is in status and errors */
            bool ran = false;
            bool declined = false;
            /** Why it did not run, or what the database said */
            QString message;
            QString status; // VALID or INVALID
            QList<CompileError> errors;
            /** The source the object had before was kept in this file; empty if it is new */
            QString previousSavedAs;
            /** Why no copy of the source the object had could be kept; empty if there is one, or nothing to keep */
            QString noCopy;
            /** The user was asked first (and agreed: a "no" is declined) */
            bool askedUser = false;
            /** A trigger that was disabled before: Oracle enabled it with the compile, and it was disabled again */
            bool disabledAgain = false;
            /** The INSTEAD OF triggers of a view, which Oracle drops when it replaces the view: those created again, and what went wrong */
            QStringList triggersKept, triggerProblems;
        };
        /** Run a CREATE OR REPLACE of a PL/SQL unit, view, trigger or type
         * and report its errors. Whether TOra asks the user first depends on
         * the type of the connection: never on Development, once for each
         * object on Test, every time on Production. The source the object had is saved
         * before it is replaced; when it cannot be, the user is asked on
         * Development and Test, and on Production it is not compiled. Not in
         * the user's session: DDL would commit what they have open. */
        virtual void compile(const QString &sql, const Unit &unit, std::function<void(const Compiled &)> done)
        {
            Q_UNUSED(sql);
            Q_UNUSED(unit);
            Compiled compiled;
            compiled.message = "nothing can be compiled here";
            done(compiled);
        }

        struct ScriptStatement
        {
            QString sql;
            bool ok = false;
            QString message;
            /** What it wrote with DBMS_OUTPUT, or why that could not be read */
            QString output, outputError;
            /** A query: its columns and its first rows */
            QStringList columns;
            QList<QStringList> rows;
            bool rowsCut = false;
            /** The rows a statement that is no query changed; -1 if not known */
            qint64 processed = -1;
        };
        struct Script
        {
            bool declined = false;
            /** Why nothing was run, if so */
            QString refused;
            QList<ScriptStatement> statements;
            /** The session had a transaction before and none after: something committed or rolled back */
            bool transactionEnded = false;
            /** The connection's type when the user was asked */
            int connectionType = Development;
            /** The user was asked first (and agreed: a "no" is declined) */
            bool askedUser = false;
        };
        /** Run these statements - each exactly as it is given, none read
         * from anywhere else - in the user's session, one after the other,
         * stopping at the first that fails, with what each wrote with
         * DBMS_OUTPUT. Nothing is committed. On a Production connection
         * the user is shown all of them first; elsewhere they are asked
         * once when something in them could be lost for good. */
        virtual void runScript(const QStringList &statements, const QString &reason, std::function<void(const Script &)> done)
        {
            Q_UNUSED(statements);
            Q_UNUSED(reason);
            Script result;
            result.refused = "scripts cannot be run here";
            done(result);
        }

        /** What became of a statement that changes something */
        struct Outcome
        {
            /** The user was shown the statement and said no */
            bool declined = false;
            /** It ran without an error */
            bool ran = false;
            /** What the database said: the rows changed, or the error */
            QString message;
            /** The session had a transaction before and none after: something committed or rolled back */
            bool transactionEnded = false;
            /** TOra committed after it, as the user's "auto commit" has it */
            bool autoCommitted = false;
            /** A block whose dynamic SQL the database commits at once, as it commits DDL */
            bool commitsInside = false;
            /** What the gate saw: the connection's type then, and whether the user was asked */
            int connectionType = Development;
            bool askedUser = false;
        };

        /** Run a query the agent wrote, in a transaction that is read only,
         * so that nothing can be changed through it, and hand over at most
         * maxRows rows with the names of their columns. In a session of its
         * own, never the user's: a transaction can be made read only at its
         * start alone. A query that runs longer than timeoutSeconds is
         * canceled. */
        virtual void runQuery(const QString &sql, int maxRows, int timeoutSeconds, std::function<void(const Rows &)> done)
        {
            Q_UNUSED(sql);
            Q_UNUSED(maxRows);
            Q_UNUSED(timeoutSeconds);
            Rows rows;
            rows.ok = false;
            rows.error = "queries cannot be run here";
            done(rows);
        }

        /** A statement the agent wrote that changes data or objects: run it
         * in the user's own session. It is never committed for them. On a
         * Production connection TOra shows it to the user first, with what
         * kind of statement it is, and runs it only if they say so; on
         * Development and Test a statement that could lose data or code
         * for good (toassistantloss.h). For the rest whether to ask is the
         * agent's own business.
         * @param kind from toAssistantTools::classify */
        virtual void runWithConsent(const QString &sql, int kind, const QString &reason, std::function<void(const Outcome &)> done)
        {
            Q_UNUSED(sql);
            Q_UNUSED(kind);
            Q_UNUSED(reason);
            Outcome outcome;
            outcome.message = "statements cannot be run here";
            done(outcome);
        }

        /** Run a statement in the session of the worksheet and hand over
         * its rows, at most maxRows of them. statementText is the
         * statement's sql unless the tool had to complete it (EXPLAIN PLAN
         * for the editor's statement, sample_rows for a checked table name).
         */
        virtual void run(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                         int maxRows, std::function<void(const Rows &)> done) = 0;

        /** As run(), for the statement that asks the server for the plan
         * of a text the agent wrote. The server may run a function of that
         * text while it plans, so nothing may be changed through it, as
         * with runQuery(). */
        virtual void runPlan(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                             int maxRows, std::function<void(const Rows &)> done)
        {
            run(statement, statementText, binds, maxRows, std::move(done));
        }

        /** The schema that names without one are looked up in */
        virtual QString currentSchema() const = 0;
        /** The text of the last statement run in the worksheet's session, by
         *  the user, run_script or execute_statement, as it was sent */
        virtual QString lastStatement() const
        {
            return QString();
        }

        /** The statement at the cursor of the active editor, or its selection */
        virtual QString editorStatement() const = 0;

        /** The whole text of the active editor, and what is selected in it; empty if there is none */
        virtual QString editorText() const
        {
            return QString();
        }
        virtual QString editorSelection() const
        {
            return QString();
        }
        /** The substitution variables ("&name") of the editor's tab; off where the editor replaces none */
        virtual toSubstitution::State editorSubstitution() const
        {
            toSubstitution::State none;
            none.On = false;
            return none;
        }
        /** The connection of the session, as the user knows it: user and database, never a password */
        virtual QString connectionLabel() const
        {
            return QString();
        }

        /** Put SQL into the editor as a new block for the user to look at
         * and run: below the text of the editor in front, or in a tab of
         * its own where that text ends in a statement the user has not
         * left. Not written if there is no editor to put it in. */
        virtual Placed proposeSql(const QString &sql, const QString &note) = 0;

        /** Whether the user has allowed rows of tables to be read for this connection */
        virtual bool sampleRowsAllowed() const = 0;

        /** Whether the session has uncommitted changes */
        virtual bool hasTransaction() const = 0;

        /** Whether a tool of the user's on this connection (a SQL Editor
         * tab, the Data tab of the Schema Browser) holds changes that are
         * not committed. The reading tools run in a session of their own
         * and do not see those. */
        virtual bool userHasUncommitted() const { return false; }

        /** The statement of the user's that is at work in the tab in front:
         * not answered yet, or a script running. The ids are those the
         * server knows its session by: SID and SERIAL# on Oracle, the
         * connection id on MySQL, the backend's pid on PostgreSQL. */
        struct UserStatement
        {
            bool running = false;
            QStringList session;
            QString sql;
            int seconds = 0;
        };
        virtual UserStatement userStatement() const { return UserStatement(); }

        /** The local index of the connection's database, if it has one.
         * What a tool finds there it takes from there in place of asking
         * the database: the index is the one catalog of completion and the
         * assistant. */
        virtual const toMetadataIndex *index() const
        {
            return nullptr;
        }
};

struct toAssistantTool
{
    /** What the tool does to the world, as the Model Context Protocol has
     * an agent told, so that its own modes of asking the user - plan mode,
     * approval of changes - treat the tool rightly */
    enum Effect
    {
        Reads,   // changes nothing: the dictionary, the editor's text, a query
        Writes,  // changes the editor or a file of the project, nothing in the database
        Changes  // changes the database
    };
    Effect effect = Reads;
    /** Doing it twice does what doing it once did */
    bool idempotent = false;

    QString name;
    /** For the model: what the tool is for and what it returns */
    QString description;
    /** The JSON schema of its input */
    QJsonObject inputSchema;
    bool enabledByDefault = true;
    /** The ids of the statements it may run */
    QStringList statements;
    /** Runs the tool. The result is an object; a tool that could not do
     * its work returns {"error": "..."} and never throws. */
    std::function<void(const QJsonObject &input, toAssistantContext &context, std::function<void(const QJsonObject &)> done)> run;
    /** It acts on what the user sees or where they type (a tab, an editor,
     * a control, a window), or changes something: it does not start while
     * the user types. */
    bool screen = false;
    /** run(), behind what stands before a tool that acts on the screen
     * (toAssistantContext::whenFree). */
    void call(const QJsonObject &input, toAssistantContext &context, std::function<void(const QJsonObject &)> done) const;
};

namespace toAssistantTools
{
    /** The characters of one value that read_results and run_query give: of
     * a longer one its start, and the answer says so (long_values_cut). */
    const int WidestValue = 2000;

    /** Every tool there is */
    const QList<toAssistantTool> &all();

    /** The tool of a name, or null */
    const toAssistantTool *find(const QString &name);

    /** Every statement a tool may run, on a database of that kind */
    const QList<toAssistantStatement> &statements(toAssistantContext::Dialect dialect = toAssistantContext::Oracle);

    /** The statement of an id for a database of that kind, or null if there is none for it */
    const toAssistantStatement *statement(const QString &id, toAssistantContext::Dialect dialect = toAssistantContext::Oracle,
                                          bool mariaDb = false);

    /** What a model is told about its place in TOra: what it can and cannot
     * do there. The same for every agent and service. */
    QString instructions();
    /** What it is told of the connection: a name for it (never a connect
     * string), the kind and version of the database, the current schema */
    QString connectionFacts(const QString &alias, const QString &database, const QString &currentSchema);

    /** What kind of statement the agent wants run */
    enum Kind
    {
        Empty,
        Query,       // SELECT, or WITH without PL/SQL in it: run_query
        Change,      // INSERT, UPDATE, DELETE, MERGE: can be rolled back
        Definition,  // DDL and everything else: Oracle and MySQL commit it at once
        Block,       // PL/SQL: may do anything
        Transaction, // COMMIT, ROLLBACK, SAVEPOINT, SET TRANSACTION: the user's alone, never run
        Several,     // more than one statement: not run
        Unsure       // classifyEveryWay: the readings do not agree
    };
    /** Looks at how the statement begins; comments in front are skipped.
     * On MySQL SHOW, DESCRIBE, EXPLAIN, TABLE and VALUES are queries too. */
    Kind classify(const QString &sql, toAssistantContext::Dialect dialect = toAssistantContext::Oracle);
    /** classify() for a session with these toScriptSplit::TextMode flags.
     *  MySQL with ModesUnknown among them: the statement is read with every
     *  setting of quotes and backslashes, and Unsure is the answer when the
     *  readings differ. @param locksRows set when a reading has FOR UPDATE */
    Kind classifyEveryWay(const QString &sql, toAssistantContext::Dialect dialect, int textModes, bool *locksRows = nullptr);
    /** What a statement compiles, if it is a CREATE of a PL/SQL unit, a
     * view, a trigger or a type. @return false if it is none
     * @param keywordLine how many lines below the start of the statement
     * the word PACKAGE, PROCEDURE and so on stands: line 1 of the errors */
    bool compileTarget(const QString &sql, toAssistantContext::Unit &unit, int *keywordLine = nullptr);
    /** The same CREATE with blanks for its OR REPLACE, so that Oracle refuses
     * it when there is such an object; every position in it stays. */
    QString withoutReplace(const QString &sql);
    /** A statement, or the source of a unit, without what ends it in a
     * script (toScriptSplit::withoutEnd). */
    QString withoutEnd(const QString &sql, toAssistantContext::Dialect dialect, int textModes, bool semicolon);
    /** The source of a trigger as DBMS_METADATA gives it, as the statements
     * it is: the CREATE, and behind it the ALTER TRIGGER that enables or
     * disables the trigger, if there is one. Sent as one text, the ALTER
     * would be read as part of the trigger's body. */
    QStringList triggerStatements(const QString &ddl);
    /** What "Undo last compile" says of an object whose earlier source is in
     * again. @param listed the status Oracle lists it with afterwards, empty
     * when it gave none @param unread why that status could not be read,
     * empty when the query ran */
    QString undoSaid(const QString &what, const QString &listed, const QString &unread);
    /** PostgreSQL: the function a query calls that acts on the server or on
     * other sessions at once, whatever the transaction (it ends a session,
     * reloads the settings, writes a file), or that runs SQL given to it as
     * a text; empty if there is none. What a stored function calls in its
     * own code is not seen. */
    QString actsOutside(const QString &sql);
    /** A text with several units, each ended by a line with "/" alone, cut
     * into them. @param firstLines the line of the text each begins at, from 1 */
    QStringList splitUnits(const QString &text, QList<int> &firstLines);

    /** A script cut into its statements by the rules of SQL*Plus: a PL/SQL
     * block or unit (BEGIN, DECLARE, CREATE PACKAGE and its like) runs to
     * a line with "/" alone, semicolons and all; any other statement ends
     * at its semicolon, which is left off, or at such a line. What is in
     * quotes or comments ends nothing. MySQL and PostgreSQL go by their own
     * clients' rules instead (toScriptSplit). */
    QStringList splitScript(const QString &script, toAssistantContext::Dialect dialect = toAssistantContext::Oracle, int textModes = 0);
    /** MySQL: the line of the script from which its statements cannot be
     *  told apart before an earlier one has run (it leaves sql_mode at
     *  something that cannot be read ahead, and the rest reads differently
     *  by the mode); 0 when the whole script is cut. splitScript gives the
     *  statements before that line. */
    int undecidedFrom(const QString &script, toAssistantContext::Dialect dialect, int textModes);
    /** Why a script is not to run: a statement with no written end above a
     *  block or routine (toScriptSplit::Statement::unitBelow); empty for none */
    QString unendedIn(const QString &script, toAssistantContext::Dialect dialect, int textModes);
    /** MySQL: the statement's code is the same whatever the session's
     *  sql_mode: no text in it ends differently by the mode. */
    bool readsOneWay(const QString &sql, toAssistantContext::Dialect dialect);
    /** While one lives, the tools read statements as a session with these
     *  toScriptSplit::TextMode flags does: set around a tool's run from
     *  toAssistantContext::textModes(). */
    class TextModes
    {
        public:
            explicit TextModes(int modes);
            ~TextModes();
            /** The flags in force */
            static int active();
            TextModes(const TextModes &) = delete;
            TextModes &operator=(const TextModes &) = delete;
        private:
            int m_before;
    };

    /** The commands of the database's own client in the script (SQL*Plus,
     *  psql, mysql): splitScript leaves them out, as Run Script does */
    QStringList clientCommands(const QString &script, toAssistantContext::Dialect dialect = toAssistantContext::Oracle, int textModes = 0);

    /** Everything an agent is told about working in TOra: the hand-written
     * part on how to work, and the list of tools made from the registry.
     * Sent as the instructions of the MCP server, and written to the
     * agent's folder as CLAUDE.md, AGENTS.md and GEMINI.md. */
    QString briefing();

    /** Actions of TOra's that an agent is not to trigger, whatever its
     * mode: committing and rolling back, closing a connection or the
     * program, dropping things, killing sessions, and what changes how
     * TOra connects. @return why not, for the agent; empty if it may */
    /** Whether the agent may press this button of a dialog with these
     * buttons: only the one that backs out - Cancel or Close if there is
     * one, else No, else an OK that is the only button. Everything that
     * agrees to something, saves or discards is the user's. Empty if it may,
     * else why not. */
    QString dialogAnswerRefused(const QStringList &buttons, const QString &wanted, bool ownTab = false);

    QString actionRefused(const toAssistantContext::GuiAction &action, int connectionType = toAssistantContext::Production);
    /** It starts a run of the user's code (the debugger, the Test tab): on a Test connection the user is asked first */
    bool actionStartsRun(const toAssistantContext::GuiAction &action);
    /** An action that executes what is in the editor: Execute, Execute
     * all, Run script, Refresh, Compile, a plan that runs the statement.
     * What it would run is held to the rules of execute_statement and
     * run_script before it is triggered (see executionRefused). */
    bool actionExecutes(const toAssistantContext::GuiAction &action);
    /** An action that works on many objects at once - recompile all that
     * is invalid, analyze, reverse a schema, extract: the user is asked
     * before it is triggered, on a connection of any type. */
    bool actionBulk(const toAssistantContext::GuiAction &action);
    /** Server Tuning's "Apply changes to session": allowed by the type of the connection */
    bool actionSetsSession(const toAssistantContext::GuiAction &action);
    /** Whether the editor's text may be executed through an action, by
     * those rules: nothing that commits or rolls back, no DDL (code goes
     * through compile_object, other DDL through execute_statement), no
     * query that locks rows. @param statements what would run, cut up
     * @return why not, for the agent; empty if it may */
    QString executionRefused(const QString &editorText, QStringList &statements,
                             toAssistantContext::Dialect dialect = toAssistantContext::Oracle, int textModes = 0);
    /** The same where the editor replaces substitution variables ("&name")
     * before a statement is sent: every statement is judged as it would be
     * sent. A value given by DEFINE, in the text or earlier in the tab,
     * could otherwise carry a COMMIT or DDL past the rules. @param tab what
     * the editor's tab holds: its values, whether it is on, its prefix */
    QString executionRefused(const QString &editorText, QStringList &statements,
                             toAssistantContext::Dialect dialect, const toSubstitution::State &tab, int textModes = 0);

    /** A query that locks the rows it reads: SELECT ... FOR UPDATE */
    bool locksRows(const QString &sql, toAssistantContext::Dialect dialect = toAssistantContext::Oracle);
    /** MySQL: SELECT ... INTO OUTFILE or DUMPFILE, which writes a file on the database server */
    bool writesServerFile(const QString &sql, toAssistantContext::Dialect dialect);
    /** What in a statement can end the user's transaction behind their
     * back, each as a few words for the user: COMMIT, ROLLBACK, EXECUTE
     * IMMEDIATE, a database link, a call of a procedure. Empty if nothing
     * of the kind is seen; which is no proof that there is none. */
    /** @param dialect whose quoting the statement is read by: a word in a
     *  text is no code */
    /** The code a CREATE makes, as "PROCEDURE name" with the whole name as
     *  written (quotes kept, comments between its parts left out); nothing
     *  when the statement is no CREATE of a package, procedure, function,
     *  trigger, type, view or event. */
    QString madeCode(const QString &sql);
    QStringList mayCommit(const QString &sql, toAssistantContext::Dialect dialect = toAssistantContext::Oracle);
    /** DDL that joins the transaction and waits for the user's commit:
     *  PostgreSQL's, other than what runs only outside a transaction. */
    bool definitionWaits(const QString &sql, toAssistantContext::Dialect dialect);
    /** A statement the database commits at once, together with whatever
     * the session had not committed: DDL, and on MySQL the other statements
     * that commit implicitly (GRANT, ANALYZE TABLE, FLUSH ...). Not a
     * session setting: ALTER SESSION and SET ROLE on Oracle, SET, USE and
     * DO on MySQL. Statements of kind Transaction are not counted: they
     * are refused before they run. */
    bool commitsAtOnce(const QString &sql, toAssistantContext::Dialect dialect = toAssistantContext::Oracle);
    /** COMMIT or ROLLBACK written as code in a PL/SQL block (not in a
     * string or comment): such a block is not run for the agent. Empty if
     * there is none. Dynamic SQL is not seen here; the transaction is
     * compared before and after instead. */
    QString transactionInBlock(const QString &sql, toAssistantContext::Dialect dialect = toAssistantContext::Oracle);

    /** Where a tool may write the file an agent names: path, relative to
     * the project folder, with its folders, in target; else the reason why
     * not. Never outside the folder, by a link in the way either, and
     * never a file an agent takes settings, instructions or commands from:
     * no name that begins with a dot (.claude, .mcp.json, .git), and none
     * of the instruction files agents read when they start. Such a file
     * would give the agent at its next start what the user switched off.
     */
    QString writeTarget(const QString &projectFolder, const QString &path, QString &target);

    /** A statement of a tool has its values as :1, :2 and so on, each maybe
     * more than once. Oracle's interface here wants every place named apart
     * and typed: this gives the statement so, and the values in the order
     * of the places. What is in quotes is left alone.
     */
    QString positionalBinds(const QString &sql, const QStringList &binds, QStringList &values);

    /** Whether text is one name of the database: letters, digits, _ $ #,
     * or anything but a double quote between double quotes */
    bool isIdentifier(const QString &text);
}
